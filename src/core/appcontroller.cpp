#include "appcontroller.hpp"
#include "windowlaunchconfig.hpp"

#include <qbuffer.h>
#include <qclipboard.h>
#include <qcoreapplication.h>
#include <qdatetime.h>
#include <qdbusconnection.h>
#include <qdbusmessage.h>
#include <qdesktopservices.h>
#include <qdir.h>
#include <qdrag.h>
#include <qevent.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qfontmetrics.h>
#include <qguiapplication.h>
#include <qimage.h>
#include <qimagereader.h>
#include <qjsengine.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalsocket.h>
#include <qmimedata.h>
#include <qmimedatabase.h>
#include <qpainter.h>
#include <qpixmap.h>
#include <qpixmapcache.h>
#include <qpointer.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <qprocess.h>
#include <qqmlengine.h>
#include <qquickwindow.h>
#include <mutex>
#include <qregularexpression.h>
#include <qsavefile.h>
#include <qsettings.h>
#include <qstandardpaths.h>
#include <qstorageinfo.h>
#include <qtextboundaryfinder.h>
#include <qtextlayout.h>
#include <qthread.h>
#include <qsysinfo.h>
#include <qtimer.h>
#include <quuid.h>
#include <qwindow.h>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>

#include "../theme/colours.hpp"
#include "../theme/m3color.hpp"
#include "../theme/tokens.hpp"
#include "archivehelper.hpp"
#include "formatutils.hpp"
#include "i18n.hpp"
#include "mimeapps.hpp"
#include "pluginmanager.hpp"
#include "thumbnailprovider.hpp"
#include "windowblur.hpp"
#include "wmhelper.hpp"

#ifdef NEST_HAS_TAGLIB
#include <fileref.h>
#include <tag.h>
#endif

namespace nest::core {

namespace {

const QStringList& allStandardPlaceIds() {
    static const QStringList kIds = {
        QStringLiteral("home"),
        QStringLiteral("recent"),
        QStringLiteral("desktop"),
        QStringLiteral("documents"),
        QStringLiteral("downloads"),
        QStringLiteral("pictures"),
        QStringLiteral("music"),
        QStringLiteral("videos"),
        QStringLiteral("public"),
        QStringLiteral("templates"),
        QStringLiteral("trash"),
    };
    return kIds;
}

struct ShortcutDef {
    const char* id;
    const char* group;
    const char* defaultSeq;
};

const QList<ShortcutDef>& defaultShortcutDefs() {
    static const QList<ShortcutDef> kDefs = {
        { "new_tab",          "nav",   "Ctrl+T" },
        { "close_tab",        "nav",   "Ctrl+W" },
        { "new_window",       "nav",   "Ctrl+N" },
        { "next_tab",         "nav",   "Ctrl+Tab" },
        { "prev_tab",         "nav",   "Ctrl+Shift+Tab" },
        { "edit_path",        "nav",   "Ctrl+L" },
        { "search",           "nav",   "Ctrl+F" },
        { "go_back",          "nav",   "Alt+Left" },
        { "go_forward",       "nav",   "Alt+Right" },
        { "go_up",            "nav",   "Alt+Up" },
        { "go_home",          "nav",   "Alt+Home" },
        { "refresh",          "nav",   "F5" },
        { "toggle_sidebar",   "nav",   "Tab" },
        { "view_list",        "nav",   "Ctrl+Alt+1" },
        { "view_grid",        "nav",   "Ctrl+Alt+2" },
        { "open_terminal",    "nav",   "F4" },
        { "open_settings",    "nav",   "Ctrl+," },
        { "new_folder",       "files", "Ctrl+Shift+N" },
        { "new_file",         "files", "Ctrl+Alt+N" },
        { "save",             "files", "Ctrl+S" },
        { "toggle_hidden",    "files", "Ctrl+H" },
        { "copy",             "files", "Ctrl+C" },
        { "cut",              "files", "Ctrl+X" },
        { "paste",            "files", "Ctrl+V" },
        { "copy_path",        "files", "Ctrl+Shift+C" },
        { "duplicate",        "files", "Ctrl+D" },
        { "select_all",       "files", "Ctrl+A" },
        { "invert_selection", "files", "Ctrl+Shift+A" },
        { "rename",           "files", "F2" },
        { "trash",            "files", "Delete" },
        { "delete_perm",      "files", "Shift+Delete" },
        { "properties",       "files", "Alt+Return" },
        { "undo",             "files", "Ctrl+Z" },
        { "redo",             "files", "Ctrl+Shift+Z" },
        { "media_play_pause", "media", "Space" },
        { "media_prev",       "media", "Left" },
        { "media_next",       "media", "Right" },
        { "media_fullscreen", "media", "F11" },
        { "media_mute",       "media", "Ctrl+M" },
        { "media_close",      "media", "Backspace" },
    };
    return kDefs;
}

struct XdgDirLookup {
    bool keyFound = false;
    QString path;
};

XdgDirLookup lookupXdgUserDir(const QString& key) {
    struct CachedXdgDirs {
        std::mutex mtx;
        QString path;
        QDateTime lastMod;
        qint64 size = -1;
        QHash<QString, QString> entries;
    };
    static CachedXdgDirs s_cache;

    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    const QString userDirsPath = cfg + QStringLiteral("/user-dirs.dirs");
    const QFileInfo fi(userDirsPath);
    const bool exists = fi.exists() && fi.isFile();
    const QDateTime lm = exists ? fi.lastModified() : QDateTime();
    const qint64 sz = exists ? fi.size() : -1;

    std::lock_guard<std::mutex> lock(s_cache.mtx);
    if (s_cache.path != userDirsPath || s_cache.lastMod != lm || s_cache.size != sz) {
        s_cache.path = userDirsPath;
        s_cache.lastMod = lm;
        s_cache.size = sz;
        s_cache.entries.clear();
        if (exists) {
            QFile f(userDirsPath);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString home = QDir::cleanPath(QDir::homePath());
                while (!f.atEnd()) {
                    const QString line = QString::fromUtf8(f.readLine()).trimmed();
                    if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                        continue;
                    const int eq = line.indexOf(QLatin1Char('='));
                    if (eq <= 0)
                        continue;
                    const QString k = line.left(eq).trimmed();
                    QString val = line.mid(eq + 1).trimmed();
                    if (val.size() >= 2 && ((val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"'))) ||
                                            (val.startsWith(QLatin1Char('\'')) && val.endsWith(QLatin1Char('\''))))) {
                        val = val.mid(1, val.size() - 2);
                    }
                    val.replace(QStringLiteral("${HOME}"), home);
                    val.replace(QStringLiteral("$HOME"), home);
                    if (!val.isEmpty() && !val.startsWith(QLatin1Char('/')))
                        val = home + QLatin1Char('/') + val;
                    const QString cleaned = QDir::cleanPath(val);
                    // Per xdg-user-dirs spec, pointing a directory to "$HOME/" disables that folder.
                    s_cache.entries.insert(k, (cleaned == home) ? QString() : cleaned);
                }
            }
        }
    }

    XdgDirLookup res;
    auto it = s_cache.entries.constFind(key);
    if (it != s_cache.entries.constEnd()) {
        res.keyFound = true;
        res.path = it.value();
    }
    return res;
}

QString resolveXdgOrStandardDir(
    const QString& xdgKey, QStandardPaths::StandardLocation stdLoc, bool allowStdFallback) {
    const XdgDirLookup xdg = lookupXdgUserDir(xdgKey);
    if (xdg.keyFound) {
        if (xdg.path.isEmpty())
            return {};
        return QFileInfo(xdg.path).isDir() ? xdg.path : QString();
    }
    if (!allowStdFallback)
        return {};
    const QString home = QDir::cleanPath(QDir::homePath());
    const QString stdPath = QDir::cleanPath(QStandardPaths::writableLocation(stdLoc));
    if (stdPath.isEmpty() || stdPath == home)
        return {};
    return QFileInfo(stdPath).isDir() ? stdPath : QString();
}

bool isUserCancelledAuthMessage(const QString& msg) {
    const QString low = msg.toLower();
    return low.contains(QStringLiteral("notauthorizeddismissed")) ||
           low.contains(QStringLiteral("dismissed")) ||
           low.contains(QStringLiteral("cancelled")) ||
           low.contains(QStringLiteral("canceled")) ||
           (low.contains(QStringLiteral("not authorized")) && low.contains(QStringLiteral("dialog")));
}

QStringList competingFileManager1ServiceNames() {
    QStringList names{ QStringLiteral("org.freedesktop.FileManager1.service") };
    const QStringList sysDirs = {
        QStringLiteral("/usr/local/share/dbus-1/services"),
        QStringLiteral("/usr/share/dbus-1/services"),
    };
    for (const QString& dirPath : sysDirs) {
        const QDir dir(dirPath);
        if (!dir.exists())
            continue;
        const QStringList files = dir.entryList({ QStringLiteral("*.service") }, QDir::Files);
        for (const QString& fname : files) {
            if (names.contains(fname))
                continue;
            QFile sf(dir.filePath(fname));
            if (!sf.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            while (!sf.atEnd()) {
                const QString line = QString::fromUtf8(sf.readLine()).trimmed();
                if (line == QLatin1String("Name=org.freedesktop.FileManager1")) {
                    names.append(fname);
                    break;
                }
            }
        }
    }
    return names;
}

bool serviceFilePointsToNest(const QString& servicePath) {
    QFile sf(servicePath);
    if (!sf.exists() || !sf.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    bool hasName = false;
    bool hasNestExec = false;
    bool hasSystemdService = false;
    while (!sf.atEnd()) {
        const QString line = QString::fromUtf8(sf.readLine()).trimmed();
        if (line == QLatin1String("Name=org.freedesktop.FileManager1"))
            hasName = true;
        else if (line.startsWith(QLatin1String("SystemdService=")))
            hasSystemdService = true;
        else if (line.startsWith(QLatin1String("Exec="))) {
            const QString cmd = line.mid(5).trimmed();
            if (cmd.contains(QLatin1String("--filemanager1")) &&
                (cmd.contains(QLatin1String("nest")) || cmd.startsWith(QCoreApplication::applicationFilePath()))) {
                hasNestExec = true;
            }
        }
    }
    return hasName && hasNestExec && !hasSystemdService;
}

bool areCompetingFileManager1ServicesShadowed() {
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        return false;
    const QString userServicesDir = dataHome + QStringLiteral("/dbus-1/services");
    const QStringList required = competingFileManager1ServiceNames();
    for (const QString& fname : required) {
        if (!serviceFilePointsToNest(userServicesDir + QLatin1Char('/') + fname))
            return false;
    }
    return true;
}

QStringList effectiveMimeAppsPathsInPriorityOrder(const QString& overridePath) {
    if (!overridePath.isEmpty())
        return { overridePath };
    QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");

    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP")
        .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    QStringList paths;
    for (const QString& de : desktops) {
        const QString p = cfgHome + QLatin1Char('/') + de.trimmed().toLower() + QStringLiteral("-mimeapps.list");
        if (QFileInfo::exists(p) && !paths.contains(p))
            paths.append(p);
    }
    const QString mainCfg = cfgHome + QStringLiteral("/mimeapps.list");
    if (!paths.contains(mainCfg))
        paths.append(mainCfg);
    for (const QString& de : desktops) {
        const QString p = dataHome + QStringLiteral("/applications/") + de.trimmed().toLower() + QStringLiteral("-mimeapps.list");
        if (QFileInfo::exists(p) && !paths.contains(p))
            paths.append(p);
    }
    const QString localApps = dataHome + QStringLiteral("/applications/mimeapps.list");
    if (QFileInfo::exists(localApps) && QFileInfo(localApps).size() > 0 && !paths.contains(localApps))
        paths.append(localApps);
    return paths;
}

QString lookupEffectiveMimeDefault(const QStringList& mimeAppsPaths, const QString& mime) {
    for (const QString& path : mimeAppsPaths) {
        QFile f(path);
        if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        bool inDefaults = false;
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.startsWith(QLatin1Char('['))) {
                inDefaults = (line == QLatin1String("[Default Applications]"));
                continue;
            }
            if (!inDefaults || line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0)
                continue;
            if (line.left(eq).trimmed() == mime) {
                const QStringList vals = line.mid(eq + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts);
                if (!vals.isEmpty())
                    return vals.first().trimmed();
            }
        }
    }
    return {};
}

QStringList allUserMimeAppsTargets(const QString& overridePath) {
    if (!overridePath.isEmpty())
        return { overridePath };
    QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");

    QStringList targets{ cfgHome + QStringLiteral("/mimeapps.list") };
    const QDir cfgDir(cfgHome);
    if (cfgDir.exists()) {
        const QStringList deLists = cfgDir.entryList({ QStringLiteral("*-mimeapps.list") }, QDir::Files);
        for (const QString& f : deLists) {
            const QString p = cfgDir.filePath(f);
            if (!targets.contains(p))
                targets.append(p);
        }
    }
    const QString localApps = dataHome + QStringLiteral("/applications/mimeapps.list");
    if (QFileInfo::exists(localApps) && QFileInfo(localApps).size() > 0 && !targets.contains(localApps))
        targets.append(localApps);
    const QDir localAppsDir(dataHome + QStringLiteral("/applications"));
    if (localAppsDir.exists()) {
        const QStringList deLists = localAppsDir.entryList({ QStringLiteral("*-mimeapps.list") }, QDir::Files);
        for (const QString& f : deLists) {
            const QString p = localAppsDir.filePath(f);
            if (QFileInfo(p).size() > 0 && !targets.contains(p))
                targets.append(p);
        }
    }
    return targets;
}

} // namespace

AppController::AppController(QObject* parent)
    : QObject(parent)
    , m_windowControlsMode(nativeTilingWm() ? QStringLiteral("close_only") : QStringLiteral("full")) {
    resetSidebarPlacesToDefault();
    m_listColumns = {
        { QStringLiteral("size"), true },
        { QStringLiteral("modified"), true },
        { QStringLiteral("type"), false },
    };
    loadSettings();
    applyPerformanceProfile();
    m_settingsWatcher = new QFileSystemWatcher(this);
    connect(m_settingsWatcher, &QFileSystemWatcher::fileChanged, this, [this](const QString&) {
        updateSettingsWatcher();
        if (QDateTime::currentMSecsSinceEpoch() - m_lastSelfSaveMs < 350)
            return;
        loadSettings();
        emit settingsChanged();
        emit mediaVolumeChanged();
        emit gridScaleChanged();
        emit listScaleChanged();
        emit bookmarkIconsChanged();
        emit shortcutsChanged();
        emit sidebarPlacesConfigChanged();
        refreshIconThemeStatus();
    });
    updateSettingsWatcher();
    QTimer::singleShot(0, this, &AppController::refreshDefaultFileManagerStatus);
    QTimer::singleShot(0, this, &AppController::refreshDefaultMediaViewerStatus);
    QTimer::singleShot(0, this, &AppController::refreshIconThemeStatus);

    m_iconConfigWatcher = new QFileSystemWatcher(this);
    {
        QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
        if (cfgHome.isEmpty())
            cfgHome = QDir::homePath() + QStringLiteral("/.config");
        const QStringList watchTargets = {
            cfgHome + QStringLiteral("/gtk-3.0/settings.ini"),
            cfgHome + QStringLiteral("/gtk-4.0/settings.ini"),
            cfgHome + QStringLiteral("/kdeglobals"),
            cfgHome + QStringLiteral("/qt6ct/qt6ct.conf"),
            cfgHome + QStringLiteral("/qt5ct/qt5ct.conf"),
            cfgHome + QStringLiteral("/lxqt/lxqt.conf"),
            cfgHome + QStringLiteral("/qtengine/config.json"),
        };
        for (const QString& path : watchTargets) {
            if (QFileInfo::exists(path))
                m_iconConfigWatcher->addPath(path);
        }
        connect(m_iconConfigWatcher, &QFileSystemWatcher::fileChanged, this, [this](const QString& changedPath) {
            if (QFileInfo::exists(changedPath) && !m_iconConfigWatcher->files().contains(changedPath))
                m_iconConfigWatcher->addPath(changedPath);
            refreshIconThemeStatus();
        });
    }
    m_mimeWatcher = new QFileSystemWatcher(this);
    connect(m_mimeWatcher, &QFileSystemWatcher::fileChanged, this, [this]() {
        updateMimeWatchers();
        refreshDefaultFileManagerStatus();
        refreshDefaultMediaViewerStatus();
    });
    connect(m_mimeWatcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        updateMimeWatchers();
        refreshDefaultFileManagerStatus();
        refreshDefaultMediaViewerStatus();
    });
    updateMimeWatchers();

    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive) {
                refreshIconThemeStatus();
                refreshDefaultFileManagerStatus();
                refreshDefaultMediaViewerStatus();
            }
        });
    }
    connect(nest::theme::Tokens::instance()->transparency(), &nest::theme::TransparencyTokens::changed, this, [this]() {
        if (!m_hasTransparencyOverride)
            emit settingsChanged();
    });
    connect(nest::theme::Colours::instance(), &nest::theme::Colours::themeVariantChanged, this, [this]() {
        if (!m_hasThemeVariantSetting) {
            const QString next = nest::theme::Colours::instance()->themeVariant();
            if (m_themeVariant != next) {
                m_themeVariant = next;
                emit settingsChanged();
            }
        }
    });
    if (!m_hasThemeVariantSetting)
        m_themeVariant = nest::theme::Colours::instance()->themeVariant();
    connect(I18n::instance(), &I18n::languageChanged, this, &AppController::sidebarPlacesConfigChanged);
    connect(I18n::instance(), &I18n::languageChanged, this, &AppController::listColumnsConfigChanged);
    if (auto* cb = QGuiApplication::clipboard()) {
        connect(cb, &QClipboard::dataChanged, this, &AppController::refreshClipboardState);
        refreshClipboardState();
    }
    if (auto* guiApp = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(guiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive) {
                refreshClipboardState();
                QTimer::singleShot(45, this, &AppController::refreshClipboardState);
            }
        });
        connect(guiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow* w) {
            if (w)
                QTimer::singleShot(45, this, &AppController::refreshClipboardState);
        });
    }
    if (QCoreApplication::instance()) {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this]() {
            if (m_deferredSaveTimer.isActive()) {
                m_deferredSaveTimer.stop();
                saveSettings();
            }
            unregisterInstance();
        });
    }
    m_trimTimer.setSingleShot(true);
    m_trimTimer.setInterval(500);
    connect(&m_trimTimer, &QTimer::timeout, this, &AppController::performTrimMemory);
    m_deferredSaveTimer.setSingleShot(true);
    m_deferredSaveTimer.setInterval(350);
    connect(&m_deferredSaveTimer, &QTimer::timeout, this, &AppController::saveSettings);
}

AppController::~AppController() {
    if (m_deferredSaveTimer.isActive()) {
        m_deferredSaveTimer.stop();
        saveSettings();
    }
    unregisterInstance();
}

AppController* AppController::instance() {
    static AppController s_instance;
    return &s_instance;
}

AppController* AppController::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    AppController* inst = instance();
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

QString AppController::settingsFilePath() const {
    if (!m_settingsFileOverride.isEmpty())
        return m_settingsFileOverride;
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return cfg + QStringLiteral("/nest/settings.json");
}

QString AppController::mimeAppsListPath() const {
    if (!m_mimeAppsListOverride.isEmpty())
        return m_mimeAppsListOverride;
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    return cfg + QStringLiteral("/mimeapps.list");
}

void AppController::setSettingsFileOverride(const QString& filePath) {
    m_settingsFileOverride = filePath;
    m_hasTransparencyOverride = false;
    m_hasThemeVariantSetting = false;
    m_themeMode = QStringLiteral("system");
    m_themeVariant = QStringLiteral("tonalspot");
    m_themeContrast = QStringLiteral("standard");
    m_useCaelestiaTheme = false;
    nest::theme::Colours::instance()->setUseCaelestiaTheme(false);
    nest::theme::Colours::instance()->setThemeMode(m_themeMode);
    nest::theme::Colours::instance()->setThemeVariant(m_themeVariant);
    nest::theme::Colours::instance()->setThemeContrast(m_themeContrast);
    m_pickerWindowMode = QStringLiteral("floating");
    m_saveSession = false;
    m_sessionTabs.clear();
    m_sessionActiveIndex = 0;
    m_sidebarSchema = 2;
    m_windowControlsMode = nativeTilingWm() ? QStringLiteral("close_only") : QStringLiteral("full");
    m_bookmarkIcons.clear();
    m_clipboardImagePasteMode = QStringLiteral("auto");
    m_showItemBackground = true;
    m_animationSpeed = 1.0;
    applyAnimationSpeedState();
    m_showClipboardBanner = true;
    m_compactContextMenu = false;
    m_showPermanentDelete = false;
    m_appColorMode = QStringLiteral("system");
    m_customAccentHex = QStringLiteral("#4285f4");
    nest::theme::Colours::instance()->setAppColorMode(m_appColorMode);
    nest::theme::Colours::instance()->setCustomAccentHex(m_customAccentHex);
    m_resumeAudioAfterVideo = false;
    m_mediaVolume = 1.0;
    m_windowMode = QStringLiteral("balanced");
    m_audioPlayerView = QStringLiteral("full");
    m_terminalApp = QStringLiteral("auto");
    m_builtInTerminalEnabled = false;
    m_showSidebarSettingsButton = true;
    m_sidebarSettingsPosition = QStringLiteral("bottom");
    m_sidebarMode = QStringLiteral("fixed");
    m_sidebarWidth = 245;
    m_showTabBar = true;
    m_autoHideTabBar = true;
    m_transferTabsOnClose = false;
    m_viewerOpenMode = QStringLiteral("current_tab");
    m_pauseMediaOnTabSwitch = false;
    m_allowSimultaneousAudio = true;
    m_defaultSortField = 0;
    m_defaultSortOrder = 0;
    m_showDuplicateAction = false;
    m_showCreateSymlinkAction = true;
    m_showSelectionBar = true;
    m_showNotificationsBar = true;
    m_showListColumnHeader = true;
    m_lastPickerOpenDir.clear();
    m_lastPickerSaveDir.clear();
    m_ignoreDefaultViewerInExplorer = false;
    m_driveSpaceMode = QStringLiteral("used");
    m_disabledDriveIds.clear();
    m_removedDriveIds.clear();
    m_revealedDriveIds.clear();
    m_driveOrder.clear();
    m_mimeDefaults.clear();
    resetSidebarPlacesToDefault();
    loadSettings();
    updateSettingsWatcher();
    emit settingsChanged();
    emit mediaVolumeChanged();
    emit gridScaleChanged();
    emit listScaleChanged();
    emit sidebarPlacesConfigChanged();
    emit sidebarDrivesConfigChanged();
}

void AppController::updateSettingsWatcher() {
    if (!m_settingsWatcher)
        return;
    const QString fp = settingsFilePath();
    const QStringList existing = m_settingsWatcher->files();
    if (!existing.isEmpty())
        m_settingsWatcher->removePaths(existing);
    if (!fp.isEmpty() && QFileInfo::exists(fp))
        m_settingsWatcher->addPath(fp);
}

void AppController::updateMimeWatchers() {
    if (!m_mimeWatcher)
        return;
    const QStringList oldFiles = m_mimeWatcher->files();
    if (!oldFiles.isEmpty())
        m_mimeWatcher->removePaths(oldFiles);
    const QStringList oldDirs = m_mimeWatcher->directories();
    if (!oldDirs.isEmpty())
        m_mimeWatcher->removePaths(oldDirs);

    if (!m_mimeAppsListOverride.isEmpty()) {
        if (QFileInfo::exists(m_mimeAppsListOverride))
            m_mimeWatcher->addPath(m_mimeAppsListOverride);
        const QString parent = QFileInfo(m_mimeAppsListOverride).absolutePath();
        if (QFileInfo::exists(parent))
            m_mimeWatcher->addPath(parent);
        return;
    }

    for (const QString& p : allUserMimeAppsTargets(m_mimeAppsListOverride)) {
        if (QFileInfo::exists(p))
            m_mimeWatcher->addPath(p);
    }
    QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");
    if (QFileInfo::exists(cfgHome))
        m_mimeWatcher->addPath(cfgHome);
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (!dataHome.isEmpty()) {
        const QString dbusDir = dataHome + QStringLiteral("/dbus-1/services");
        if (QFileInfo::exists(dbusDir))
            m_mimeWatcher->addPath(dbusDir);
    }
}

void AppController::setMimeAppsListOverride(const QString& filePath) {
    m_mimeAppsListOverride = filePath;
    updateMimeWatchers();
    refreshDefaultFileManagerStatus();
    refreshDefaultMediaViewerStatus();
}

void AppController::resetSidebarPlacesToDefault() {
    m_sidebarPlaces = {
        { QStringLiteral("home"), true },
        { QStringLiteral("recent"), true },
        { QStringLiteral("desktop"), true },
        { QStringLiteral("documents"), true },
        { QStringLiteral("downloads"), true },
        { QStringLiteral("pictures"), true },
        { QStringLiteral("music"), true },
        { QStringLiteral("videos"), true },
        { QStringLiteral("public"), false },
        { QStringLiteral("templates"), false },
        { QStringLiteral("trash"), true },
    };
}

QString AppController::instanceRegistryDir() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (base.isEmpty())
        base = QDir::tempPath();
    const QString dir = base + QStringLiteral("/nest-instances");
    QDir().mkpath(dir);
    return dir;
}

QList<AppController::LiveInstanceInfo> AppController::liveInstances(const QString& excludeId) {
    struct SortEntry {
        LiveInstanceInfo info;
        qint64 createdMs = 0;
    };
    QList<SortEntry> found;
    QDir dir(instanceRegistryDir());
    const QFileInfoList entries = dir.entryInfoList(QStringList{ QStringLiteral("*.json") }, QDir::Files);
    for (const QFileInfo& fi : entries) {
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) {
            QFile::remove(fi.absoluteFilePath());
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        f.close();
        if (!doc.isObject()) {
            QFile::remove(fi.absoluteFilePath());
            continue;
        }
        const QJsonObject obj = doc.object();
        const qint64 pid = obj.value(QLatin1String("pid")).toInteger(0);
        if (pid <= 0 || (::kill(static_cast<pid_t>(pid), 0) != 0 && errno != EPERM)) {
            QFile::remove(fi.absoluteFilePath());
            continue;
        }
        const QString id = obj.value(QLatin1String("id")).toString();
        const QString socket = obj.value(QLatin1String("socket")).toString();
        const QString role = obj.value(QLatin1String("role")).toString(QStringLiteral("explorer"));
        const QString subRole = obj.value(QLatin1String("subRole")).toString();
        const int ipcVersion = obj.value(QLatin1String("ipcVersion")).toInt(1);
        const qint64 createdMs = obj.value(QLatin1String("createdMs")).toInteger(0);
        if (id.isEmpty() || socket.isEmpty() || id == excludeId)
            continue;
        found.append({ LiveInstanceInfo{ id, pid, socket, role, subRole, ipcVersion }, createdMs });
    }
    std::sort(found.begin(), found.end(), [](const SortEntry& a, const SortEntry& b) {
        if (a.createdMs != b.createdMs)
            return a.createdMs < b.createdMs;
        if (a.info.pid != b.info.pid)
            return a.info.pid < b.info.pid;
        return a.info.id < b.info.id;
    });
    QList<LiveInstanceInfo> result;
    result.reserve(found.size());
    for (const SortEntry& e : found)
        result.append(e.info);
    return result;
}

QList<AppController::LiveInstanceInfo> AppController::liveExplorerInstances(const QString& excludeId) {
    QList<LiveInstanceInfo> result;
    for (const LiveInstanceInfo& info : liveInstances(excludeId)) {
        if (info.role == QLatin1String("explorer"))
            result.append(info);
    }
    return result;
}

QString AppController::readSavedWindowMode() {
    QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfgDir.isEmpty())
        cfgDir = QDir::homePath() + QStringLiteral("/.config");
    const QString path = cfgDir + QStringLiteral("/nest/settings.json");
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) {
            const QString wm = doc.object().value(QStringLiteral("windowMode")).toString();
            if (wm == QLatin1String("single") || wm == QLatin1String("multi"))
                return wm;
        }
    }
    return QStringLiteral("balanced");
}

bool AppController::trySendToExistingInstance(const QStringList& paths) {
    const QList<LiveInstanceInfo> explorers = liveExplorerInstances();
    for (const LiveInstanceInfo& target : explorers) {
        QLocalSocket sock;
        sock.connectToServer(target.socket);
        if (!sock.waitForConnected(150)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + target.id + QStringLiteral(".json"));
            continue;
        }

        QJsonObject msg;
        msg.insert(QStringLiteral("cmd"), QStringLiteral("openPaths"));
        msg.insert(QStringLiteral("paths"), QJsonArray::fromStringList(paths));
        const QByteArray payload = QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n';
        sock.write(payload);
        sock.waitForBytesWritten(300);
        sock.disconnectFromServer();
        return true;
    }
    return false;
}

bool AppController::trySpawnWindowInExistingProcess(const QJsonObject& configJson, bool waitForPickerResult,
    int* outExitCode, QStringList* outPaths) {
    const QList<LiveInstanceInfo> all = liveInstances();
    for (const LiveInstanceInfo& target : all) {
        if (target.ipcVersion < 2)
            continue;
        QLocalSocket sock;
        sock.connectToServer(target.socket);
        if (!sock.waitForConnected(150)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + target.id + QStringLiteral(".json"));
            continue;
        }

        QJsonObject msg;
        msg.insert(QStringLiteral("type"), QStringLiteral("spawn_window"));
        msg.insert(QStringLiteral("config"), configJson);
        sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
        if (!sock.waitForBytesWritten(300)) {
            sock.abort();
            continue;
        }

        QByteArray buf;
        bool acked = false;
        const qint64 nonPickerDeadline = QDateTime::currentMSecsSinceEpoch() + 3000;
        while (true) {
            int nlIdx = buf.indexOf('\n');
            while (nlIdx < 0) {
                if (!waitForPickerResult && QDateTime::currentMSecsSinceEpoch() >= nonPickerDeadline)
                    break;
                if (sock.bytesAvailable() == 0 && !sock.waitForReadyRead(waitForPickerResult ? 500 : 250)) {
                    if (sock.state() != QLocalSocket::ConnectedState)
                        break;
                    continue;
                }
                buf.append(sock.readAll());
                nlIdx = buf.indexOf('\n');
            }
            if (nlIdx < 0)
                break;

            const QByteArray line = buf.left(nlIdx).trimmed();
            buf.remove(0, nlIdx + 1);
            if (line == QByteArrayLiteral("ACK")) {
                acked = true;
                if (!waitForPickerResult) {
                    if (outExitCode)
                        *outExitCode = 0;
                    sock.disconnectFromServer();
                    return true;
                }
                continue;
            }
            if (line == QByteArrayLiteral("OK")) {
                if (outExitCode)
                    *outExitCode = 0;
                sock.disconnectFromServer();
                return true;
            }
            if (line.startsWith("DONE:")) {
                const QJsonDocument doneDoc = QJsonDocument::fromJson(line.mid(5));
                const QJsonObject doneObj = doneDoc.object();
                if (outExitCode)
                    *outExitCode = doneObj.value(QLatin1String("exitCode")).toInt(1);
                if (outPaths) {
                    outPaths->clear();
                    const QJsonArray arr = doneObj.value(QLatin1String("paths")).toArray();
                    for (const QJsonValue& v : arr) {
                        const QString p = v.toString();
                        if (!p.isEmpty())
                            outPaths->append(p);
                    }
                }
                sock.disconnectFromServer();
                return true;
            }
        }

        if (acked) {
            if (outExitCode)
                *outExitCode = 1;
            return true;
        }
    }
    return false;
}

void AppController::writeInstanceRegistration() const {
    if (m_windowInstanceId.isEmpty() || m_ipcSocketName.isEmpty())
        return;
    static const qint64 s_createdMs = QDateTime::currentMSecsSinceEpoch();
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), m_windowInstanceId);
    obj.insert(QStringLiteral("pid"), static_cast<qint64>(QCoreApplication::applicationPid()));
    obj.insert(QStringLiteral("socket"), m_ipcSocketName);
    obj.insert(QStringLiteral("role"), m_windowRole);
    obj.insert(QStringLiteral("subRole"), m_windowSubRole);
    obj.insert(QStringLiteral("ipcVersion"), 2);
    obj.insert(QStringLiteral("createdMs"), s_createdMs);

    const QString path = instanceRegistryDir() + QLatin1Char('/') + m_windowInstanceId + QStringLiteral(".json");
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void AppController::unregisterInstance() {
    if (!m_windowInstanceId.isEmpty()) {
        QFile::remove(instanceRegistryDir() + QLatin1Char('/') + m_windowInstanceId + QStringLiteral(".json"));
        m_windowInstanceId.clear();
    }
    if (m_ipcServer) {
        m_ipcServer->close();
        if (!m_ipcSocketName.isEmpty())
            QLocalServer::removeServer(m_ipcSocketName);
        m_ipcSocketName.clear();
    }
}

void AppController::setWindowRole(const QString& role) {
    QString normalized = QStringLiteral("explorer");
    if (role == QLatin1String("media") || role == QLatin1String("picker"))
        normalized = role;
    if (m_windowRole == normalized)
        return;
    m_windowRole = normalized;
    if (m_windowRole == QLatin1String("explorer"))
        m_windowSubRole.clear();
    writeInstanceRegistration();
    emit windowRoleChanged();
}

void AppController::setWindowSubRole(const QString& subRole) {
    const QString norm = (subRole == QLatin1String("media") || subRole == QLatin1String("audio") || subRole == QLatin1String("text"))
        ? subRole : QString();
    if (m_windowSubRole == norm)
        return;
    m_windowSubRole = norm;
    writeInstanceRegistration();
    emit windowRoleChanged();
}

void AppController::syncAggregateInstanceRole() {
    QString bestRole;
    QString bestSubRole;
    for (auto it = m_managedWindows.begin(); it != m_managedWindows.end();) {
        if (!it->window || !it->config) {
            it = m_managedWindows.erase(it);
            continue;
        }
        const QString role = it->config->property("windowRole").toString();
        const bool picker = it->config->property("isPickerMode").toBool();
        if (!picker && role == QLatin1String("explorer")) {
            bestRole = QStringLiteral("explorer");
            bestSubRole.clear();
            break;
        }
        if (role == QLatin1String("media") && bestRole.isEmpty()) {
            bestRole = QStringLiteral("media");
            bestSubRole = it->config->property("windowSubRole").toString();
        } else if (bestRole.isEmpty()) {
            bestRole = role.isEmpty() ? QStringLiteral("explorer") : role;
        }
        ++it;
    }
    if (!bestRole.isEmpty()) {
        const bool changed = (m_windowRole != bestRole || m_windowSubRole != bestSubRole);
        m_windowRole = bestRole;
        m_windowSubRole = bestSubRole;
        if (changed) {
            writeInstanceRegistration();
            emit windowRoleChanged();
        }
    }
}

void AppController::registerManagedWindow(QObject* window, QObject* winCfg) {
    if (!window || !winCfg)
        return;
    for (const ManagedWindowEntry& e : std::as_const(m_managedWindows)) {
        if (e.window == window)
            return;
    }
    m_managedWindows.push_back(ManagedWindowEntry{ window, winCfg, QDateTime::currentMSecsSinceEpoch() });
    if (auto* wcfg = qobject_cast<WindowLaunchConfig*>(winCfg))
        connect(wcfg, &WindowLaunchConfig::windowRoleChanged, this, &AppController::syncAggregateInstanceRole, Qt::UniqueConnection);
    connect(window, &QObject::destroyed, this, [this, window]() {
        removeManagedWindow(window);
    });
    syncAggregateInstanceRole();
}

void AppController::markWindowActivated(QObject* window) {
    if (!window)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (ManagedWindowEntry& e : m_managedWindows) {
        if (e.window == window) {
            e.lastActivatedMs = now;
            return;
        }
    }
}

QString AppController::preferredExplorerInstanceId(const QString& excludeInstanceId) const {
    QString bestId;
    qint64 bestTs = -1;
    for (const ManagedWindowEntry& e : m_managedWindows) {
        if (!e.window || !e.config)
            continue;
        if (e.config->property("isPickerMode").toBool() ||
            e.config->property("windowRole").toString() != QLatin1String("explorer")) {
            continue;
        }
        const QString id = e.config->property("windowInstanceId").toString();
        if (!excludeInstanceId.isEmpty() && id == excludeInstanceId)
            continue;
        if (e.lastActivatedMs >= bestTs) {
            bestTs = e.lastActivatedMs;
            bestId = id;
        }
    }
    return bestId;
}

void AppController::removeManagedWindow(QObject* window) {
    bool removed = false;
    for (auto it = m_managedWindows.begin(); it != m_managedWindows.end();) {
        if (!it->window || it->window == window) {
            it = m_managedWindows.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (!removed && m_managedWindows.isEmpty()) {
        unregisterInstance();
        return;
    }
    if (m_managedWindows.isEmpty()) {
        unregisterInstance();
        if (!qEnvironmentVariableIsSet("QT_QTESTLIB_RUNNING")) {
            QTimer::singleShot(250, this, [this]() {
                if (m_managedWindows.isEmpty())
                    QCoreApplication::quit();
            });
        }
    } else {
        syncAggregateInstanceRole();
    }
}

void AppController::unregisterWindow(QObject* window) {
    removeManagedWindow(window);
    if (window) {
        if (auto* qw = qobject_cast<QQuickWindow*>(window))
            qw->releaseResources();
        window->deleteLater();
    }
    trimMemory();
}

void AppController::setQmlEngine(QQmlEngine* engine) {
    m_qmlEngine = engine;
}

void AppController::trimMemory() {
    QPixmapCache::clear();
    IconProvider::trimCaches();
    m_trimTimer.start();
}

void AppController::performTrimMemory() {
    QPixmapCache::clear();
    IconProvider::trimCaches();
    if (m_performanceProfile == QLatin1String("low_memory"))
        ThumbnailProvider::trimCaches();
    if (m_qmlEngine) {
        m_qmlEngine->collectGarbage();
        m_qmlEngine->trimComponentCache();
    }
#ifdef __GLIBC__
    malloc_trim(0);
#endif
}

bool AppController::isPrimaryExplorerWindow(QObject* window) const {
    if (!window)
        return false;
    const QString prefId = preferredExplorerInstanceId();
    for (const ManagedWindowEntry& e : m_managedWindows) {
        if (!e.window || !e.config)
            continue;
        if (!e.config->property("isPickerMode").toBool() &&
            e.config->property("windowRole").toString() == QLatin1String("explorer")) {
            if (!prefId.isEmpty())
                return e.config->property("windowInstanceId").toString() == prefId && e.window == window;
            return e.window == window;
        }
    }
    return false;
}

bool AppController::hasOtherExplorerWindow(const QString& callerInstanceId) const {
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    if (!preferredExplorerInstanceId(cid).isEmpty())
        return true;
    return !liveExplorerInstances(m_windowInstanceId).isEmpty();
}

bool AppController::sendTabsToOtherExplorer(const QVariantList& tabs, const QString& callerInstanceId) const {
    if (tabs.isEmpty())
        return false;
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    const QString targetId = preferredExplorerInstanceId(cid);
    if (!targetId.isEmpty()) {
        emit const_cast<AppController*>(this)->mergeTabsForWindowRequested(targetId, tabs);
        return true;
    }
    const QList<LiveInstanceInfo> peers = liveExplorerInstances(m_windowInstanceId);
    for (const LiveInstanceInfo& peer : peers) {
        QLocalSocket sock;
        sock.connectToServer(peer.socket);
        if (!sock.waitForConnected(150)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + peer.id + QStringLiteral(".json"));
            continue;
        }
        QJsonObject msg;
        msg.insert(QStringLiteral("cmd"), QStringLiteral("mergeTabs"));
        msg.insert(QStringLiteral("tabs"), QJsonArray::fromVariantList(tabs));
        sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
        sock.waitForBytesWritten(300);
        sock.disconnectFromServer();
        return true;
    }
    return false;
}

bool AppController::sendAudioToOtherExplorer(const QVariantMap& audioState, const QString& callerInstanceId) const {
    if (audioState.isEmpty())
        return false;
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    const QString targetId = preferredExplorerInstanceId(cid);
    if (!targetId.isEmpty()) {
        emit const_cast<AppController*>(this)->audioTransferForWindowRequested(targetId, audioState);
        return true;
    }
    const QList<LiveInstanceInfo> peers = liveExplorerInstances(m_windowInstanceId);
    for (const LiveInstanceInfo& peer : peers) {
        QLocalSocket sock;
        sock.connectToServer(peer.socket);
        if (!sock.waitForConnected(150)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + peer.id + QStringLiteral(".json"));
            continue;
        }
        QJsonObject msg;
        msg.insert(QStringLiteral("cmd"), QStringLiteral("transferAudio"));
        msg.insert(QStringLiteral("state"), QJsonObject::fromVariantMap(audioState));
        sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
        sock.waitForBytesWritten(300);
        sock.disconnectFromServer();
        return true;
    }
    return false;
}

bool AppController::revealFileInExplorer(const QString& filePath, const QString& callerInstanceId) {
    if (filePath.isEmpty())
        return false;
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    const QString targetId = preferredExplorerInstanceId(cid);
    const QStringList payload{ QStringLiteral("__REVEAL__:") + filePath };
    if (!targetId.isEmpty()) {
        emit openPathsForWindowRequested(targetId, payload);
        return true;
    }
    return trySendToExistingInstance(payload);
}

bool AppController::notifyHandoffComplete(const QString& targetInstanceId, const QString& kind) {
    if (targetInstanceId.isEmpty())
        return false;
    for (const ManagedWindowEntry& e : std::as_const(m_managedWindows)) {
        if (e.window && e.config && e.config->property("windowInstanceId").toString() == targetInstanceId) {
            emit handoffCompleteForWindowRequested(targetInstanceId, kind);
            return true;
        }
    }
    if (targetInstanceId == m_windowInstanceId)
        return false;
    const QString sockName = QStringLiteral("nest-fm-%1").arg(targetInstanceId);
    QLocalSocket sock;
    sock.connectToServer(sockName);
    if (!sock.waitForConnected(150))
        return false;
    QJsonObject msg;
    msg.insert(QStringLiteral("cmd"), QStringLiteral("handoffComplete"));
    msg.insert(QStringLiteral("kind"), kind);
    sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
    sock.waitForBytesWritten(250);
    sock.disconnectFromServer();
    return true;
}

void AppController::pauseMusicInOtherWindows(const QString& callerInstanceId) {
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    emit pauseMusicForOtherWindowsRequested(cid);
    const QList<LiveInstanceInfo> all = liveInstances(m_windowInstanceId);
    for (const LiveInstanceInfo& peer : all) {
        QLocalSocket sock;
        sock.connectToServer(peer.socket);
        if (!sock.waitForConnected(120)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + peer.id + QStringLiteral(".json"));
            continue;
        }
        QJsonObject msg;
        msg.insert(QStringLiteral("cmd"), QStringLiteral("pauseMusic"));
        sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
        sock.waitForBytesWritten(200);
        sock.disconnectFromServer();
    }
}

void AppController::resumeMusicInOtherWindows(const QString& callerInstanceId) {
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    emit resumeMusicForOtherWindowsRequested(cid);
    const QList<LiveInstanceInfo> all = liveInstances(m_windowInstanceId);
    for (const LiveInstanceInfo& peer : all) {
        QLocalSocket sock;
        sock.connectToServer(peer.socket);
        if (!sock.waitForConnected(120)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + peer.id + QStringLiteral(".json"));
            continue;
        }
        QJsonObject msg;
        msg.insert(QStringLiteral("cmd"), QStringLiteral("resumeMusic"));
        sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
        sock.waitForBytesWritten(200);
        sock.disconnectFromServer();
    }
}

void AppController::pauseMediaInOtherWindows(const QString& callerInstanceId) {
    if (m_allowSimultaneousAudio)
        return;
    const QString cid = callerInstanceId.isEmpty() ? m_windowInstanceId : callerInstanceId;
    emit pauseMediaForOtherWindowsRequested(cid);
    const QList<LiveInstanceInfo> all = liveInstances(m_windowInstanceId);
    for (const LiveInstanceInfo& peer : all) {
        QLocalSocket sock;
        sock.connectToServer(peer.socket);
        if (!sock.waitForConnected(120)) {
            QFile::remove(instanceRegistryDir() + QLatin1Char('/') + peer.id + QStringLiteral(".json"));
            continue;
        }
        QJsonObject msg;
        msg.insert(QStringLiteral("cmd"), QStringLiteral("pauseMedia"));
        sock.write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
        sock.waitForBytesWritten(200);
        sock.disconnectFromServer();
    }
}

void AppController::focusMainWindow(QWindow* window) {
    WmHelper::focusWindow(window, QCoreApplication::applicationPid());
    if (window) {
        if (!window->isVisible())
            window->show();
        window->raise();
        window->requestActivate();
    }
}

void AppController::openNewExplorerWindow(const QString& path, const QString& viewMode, const QVariantMap& viewerState) {
    if (m_windowMode == QLatin1String("single"))
        return;
    QJsonObject cfg;
    if (!path.isEmpty())
        cfg.insert(QStringLiteral("startupPaths"), QJsonArray{ path });
    if (!viewMode.isEmpty())
        cfg.insert(QStringLiteral("startupViewMode"), viewMode);
    if (!viewerState.isEmpty())
        cfg.insert(QStringLiteral("startupTabState"), QJsonObject::fromVariantMap(viewerState));
    cfg.insert(QStringLiteral("windowRole"), QStringLiteral("explorer"));
    emit spawnWindowRequested(cfg, nullptr);
}

void AppController::openInSeparateWindow(const QString& kind, const QString& path, const QVariantMap& extra) {
    const bool forceStandalone = extra.value(QStringLiteral("forceStandalone"), false).toBool();
    if (kind.isEmpty() || path.isEmpty() || (!forceStandalone && m_windowMode == QLatin1String("single")))
        return;

    QJsonObject cfg;
    if (kind == QLatin1String("plugin_viewer")) {
        cfg.insert(QStringLiteral("startupPluginViewerId"), extra.value(QStringLiteral("viewerKey")).toString());
        cfg.insert(QStringLiteral("startupPluginFilePath"), path);
        cfg.insert(QStringLiteral("startupStandalonePlugin"), true);
        if (!extra.isEmpty())
            cfg.insert(QStringLiteral("startupTabState"), QJsonObject::fromVariantMap(extra));
        const QString dir = QFileInfo(path).absolutePath();
        if (!dir.isEmpty())
            cfg.insert(QStringLiteral("startupPaths"), QJsonArray{ dir });
        cfg.insert(QStringLiteral("windowRole"), QStringLiteral("plugin"));
        cfg.insert(QStringLiteral("windowSubRole"), QStringLiteral("viewer"));
        emit spawnWindowRequested(cfg, nullptr);
        return;
    }

    if (kind == QLatin1String("plugin_page")) {
        cfg.insert(QStringLiteral("startupPluginPageUri"), path);
        cfg.insert(QStringLiteral("startupStandalonePlugin"), true);
        if (!extra.value(QStringLiteral("windowTitle")).toString().isEmpty())
            cfg.insert(QStringLiteral("startupWindowTitle"), extra.value(QStringLiteral("windowTitle")).toString());
        if (!extra.value(QStringLiteral("windowIcon")).toString().isEmpty())
            cfg.insert(QStringLiteral("startupWindowIcon"), extra.value(QStringLiteral("windowIcon")).toString());
        if (!extra.isEmpty())
            cfg.insert(QStringLiteral("startupTabState"), QJsonObject::fromVariantMap(extra));
        const QString startDir = extra.value(QStringLiteral("cwd")).toString();
        if (!startDir.isEmpty())
            cfg.insert(QStringLiteral("startupPaths"), QJsonArray{ startDir });
        cfg.insert(QStringLiteral("windowRole"), QStringLiteral("plugin"));
        cfg.insert(QStringLiteral("windowSubRole"), QStringLiteral("page"));
        emit spawnWindowRequested(cfg, nullptr);
        return;
    }

    if (kind == QLatin1String("text")) {
        cfg.insert(QStringLiteral("startupTextPath"), path);
    } else if (kind == QLatin1String("audio")) {
        cfg.insert(QStringLiteral("startupAudioPath"), path);
        cfg.insert(QStringLiteral("startupAudioStandalone"), true);
    } else {
        cfg.insert(QStringLiteral("startupMediaPath"), path);
    }

    const int posMs = extra.value(QStringLiteral("positionMs")).toInt();
    if (posMs > 0)
        cfg.insert(QStringLiteral("startupMediaPosMs"), posMs);
    if (extra.value(QStringLiteral("muted")).toBool())
        cfg.insert(QStringLiteral("startupMediaMuted"), true);
    if (!extra.isEmpty())
        cfg.insert(QStringLiteral("startupTabState"), QJsonObject::fromVariantMap(extra));

    const QString dir = QFileInfo(path).absolutePath();
    if (!dir.isEmpty())
        cfg.insert(QStringLiteral("startupPaths"), QJsonArray{ dir });
    cfg.insert(QStringLiteral("windowRole"), QStringLiteral("media"));
    cfg.insert(QStringLiteral("windowSubRole"), kind);
    emit spawnWindowRequested(cfg, nullptr);
}

void AppController::startIpcServer(const QString& initialRole, const QString& initialSubRole) {
    if (m_ipcServer)
        return;

    if (initialRole == QLatin1String("media") || initialRole == QLatin1String("picker") || initialRole == QLatin1String("plugin"))
        m_windowRole = initialRole;
    else
        m_windowRole = QStringLiteral("explorer");
    m_windowSubRole = initialSubRole;
    m_windowInstanceId = QStringLiteral("%1-%2")
                             .arg(QCoreApplication::applicationPid())
                             .arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
    m_ipcSocketName = QStringLiteral("nest-fm-%1").arg(m_windowInstanceId);

    QLocalServer::removeServer(m_ipcSocketName);
    m_ipcServer = new QLocalServer(this);
    m_ipcServer->listen(m_ipcSocketName);
    writeInstanceRegistration();

    connect(m_ipcServer, &QLocalServer::newConnection, this, [this]() {
        while (QLocalSocket* client = m_ipcServer->nextPendingConnection()) {
            auto handleLines = [this, client](bool flushAll) {
                QByteArray buf = client->property("ipcBuf").toByteArray() + client->readAll();
                QStringList plainPaths;
                int nlIdx = -1;
                while ((nlIdx = buf.indexOf('\n')) >= 0) {
                    const QByteArray rawLine = buf.left(nlIdx).trimmed();
                    buf.remove(0, nlIdx + 1);
                    if (rawLine.isEmpty())
                        continue;
                    if (rawLine.startsWith('{')) {
                        const QJsonDocument doc = QJsonDocument::fromJson(rawLine);
                        if (doc.isObject()) {
                            const QJsonObject obj = doc.object();
                            const QString type = obj.value(QLatin1String("type")).toString();
                            if (type == QLatin1String("spawn_window")) {
                                const QJsonObject cfg = obj.value(QLatin1String("config")).toObject();
                                emit spawnWindowRequested(cfg, client);
                                continue;
                            }
                            const QString cmd = obj.value(QLatin1String("cmd")).toString();
                            if (cmd == QLatin1String("mergeTabs")) {
                                const QVariantList tabs = obj.value(QLatin1String("tabs")).toArray().toVariantList();
                                if (!tabs.isEmpty())
                                    emit mergeTabsRequested(tabs);
                                continue;
                            }
                            if (cmd == QLatin1String("transferAudio")) {
                                const QVariantMap st = obj.value(QLatin1String("state")).toObject().toVariantMap();
                                if (!st.isEmpty())
                                    emit audioTransferRequested(st);
                                continue;
                            }
                            if (cmd == QLatin1String("handoffComplete")) {
                                const QString kind = obj.value(QLatin1String("kind")).toString();
                                emit handoffCompleteRequested(kind);
                                continue;
                            }
                            if (cmd == QLatin1String("pauseMusic")) {
                                emit pauseMusicRequested();
                                continue;
                            }
                            if (cmd == QLatin1String("resumeMusic")) {
                                emit resumeMusicRequested();
                                continue;
                            }
                            if (cmd == QLatin1String("pauseMedia")) {
                                if (!m_allowSimultaneousAudio)
                                    emit pauseMediaRequested();
                                continue;
                            }
                            if (cmd == QLatin1String("openStandalone")) {
                                const QString kind = obj.value(QLatin1String("kind")).toString();
                                const QString path = obj.value(QLatin1String("path")).toString();
                                const QVariantMap extra = obj.value(QLatin1String("extra")).toObject().toVariantMap();
                                if (!kind.isEmpty() && !path.isEmpty())
                                    emit standaloneOpenRequested(kind, path, extra);
                                continue;
                            }
                            if (cmd == QLatin1String("openPaths")) {
                                QStringList paths;
                                const QJsonArray arr = obj.value(QLatin1String("paths")).toArray();
                                for (const QJsonValue& v : arr) {
                                    const QString p = v.toString().trimmed();
                                    if (!p.isEmpty())
                                        paths.append(p);
                                }
                                emit openPathsRequested(paths);
                                continue;
                            }
                        }
                    }
                    plainPaths.append(QString::fromUtf8(rawLine));
                }
                if (flushAll && !buf.trimmed().isEmpty()) {
                    plainPaths.append(QString::fromUtf8(buf.trimmed()));
                    buf.clear();
                }
                client->setProperty("ipcBuf", buf);
                if (!plainPaths.isEmpty())
                    emit openPathsRequested(plainPaths);
            };
            connect(client, &QLocalSocket::readyRead, this, [client, handleLines]() {
                handleLines(false);
            });
            connect(client, &QLocalSocket::disconnected, this, [client, handleLines]() {
                handleLines(true);
                client->deleteLater();
            });
        }
    });
}

void AppController::loadSettings() {
    const QString targetPath = settingsFilePath();
    QFile file(targetPath);
    if (!file.open(QIODevice::ReadOnly))
        return;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;

    const QJsonObject obj = doc.object();
    m_windowWidth = std::clamp(obj.value(QStringLiteral("windowWidth")).toInt(1060), 520, 3840);
    m_windowHeight = std::clamp(obj.value(QStringLiteral("windowHeight")).toInt(660), 400, 2160);
    const QString vm = obj.value(QStringLiteral("defaultViewMode")).toString();
    if (vm == QLatin1String("list") || vm == QLatin1String("grid"))
        m_defaultViewMode = vm;
    m_defaultSortField = std::clamp(obj.value(QStringLiteral("defaultSortField")).toInt(0), 0, 3);
    m_defaultSortOrder = std::clamp(obj.value(QStringLiteral("defaultSortOrder")).toInt(0), 0, 1);
    m_showHidden = obj.value(QStringLiteral("showHidden")).toBool(false);
    m_foldersFirst = obj.value(QStringLiteral("foldersFirst")).toBool(true);

    const QString tm = obj.value(QStringLiteral("themeMode")).toString(QStringLiteral("system"));
    m_themeMode = (tm == QLatin1String("light") || tm == QLatin1String("dark")) ? tm : QStringLiteral("system");
    nest::theme::Colours::instance()->setThemeMode(m_themeMode);

    const QString tc = obj.value(QStringLiteral("themeContrast")).toString(QStringLiteral("standard"));
    m_themeContrast = nest::theme::normalizeM3ContrastName(tc);
    nest::theme::Colours::instance()->setThemeContrast(m_themeContrast);

    bool hasExplicitCaelestiaFlag = obj.contains(QStringLiteral("useCaelestiaTheme"));
    const bool legacyUseCaelestia = hasExplicitCaelestiaFlag && obj.value(QStringLiteral("useCaelestiaTheme")).toBool(false);

    if (obj.contains(QStringLiteral("themeVariant"))) {
        m_hasThemeVariantSetting = true;
        const QString rawVar = obj.value(QStringLiteral("themeVariant")).toString().trimmed();
        if (rawVar.compare(QLatin1String("caelestia"), Qt::CaseInsensitive) == 0 ||
            legacyUseCaelestia ||
            (rawVar.compare(QLatin1String("system"), Qt::CaseInsensitive) == 0 && !hasExplicitCaelestiaFlag)) {
            m_themeVariant = QStringLiteral("caelestia");
        } else if (rawVar.compare(QLatin1String("system"), Qt::CaseInsensitive) == 0) {
            m_themeVariant = QStringLiteral("tonalspot");
        } else if (rawVar.startsWith(QLatin1String("plugin:"))) {
            m_themeVariant = rawVar;
        } else {
            m_themeVariant = nest::theme::normalizeM3VariantName(rawVar);
        }
    } else {
        m_hasThemeVariantSetting = false;
        m_themeVariant = legacyUseCaelestia ? QStringLiteral("caelestia") : QStringLiteral("tonalspot");
    }
    m_useCaelestiaTheme = (m_themeVariant == QLatin1String("caelestia"));
    nest::theme::Colours::instance()->setThemeVariant(m_themeVariant);

    const QString pwm = obj.value(QStringLiteral("pickerWindowMode")).toString(QStringLiteral("floating"));
    m_pickerWindowMode = (pwm == QLatin1String("tiled")) ? QStringLiteral("tiled") : QStringLiteral("floating");

    m_saveSession = obj.value(QStringLiteral("saveSession")).toBool(false);
    m_sessionTabs = obj.value(QStringLiteral("sessionTabs")).toArray().toVariantList();
    m_sessionActiveIndex = std::max(0, obj.value(QStringLiteral("sessionActiveIndex")).toInt(0));

    if (obj.contains(QStringLiteral("transparencyEnabled"))) {
        m_hasTransparencyOverride = true;
        m_transparencyEnabled = obj.value(QStringLiteral("transparencyEnabled")).toBool(false);
        nest::theme::Tokens::instance()->transparency()->setUserOverride(m_transparencyEnabled);
    }

    const int rawScale = obj.value(QStringLiteral("uiScale")).toInt(100);
    m_uiScale = std::clamp(((rawScale + 2) / 5) * 5, 85, 130);
    nest::theme::Tokens::instance()->setUiScale(static_cast<qreal>(m_uiScale) / 100.0);

    const QString fsRaw = obj.value(QStringLiteral("fontStyle")).toString(QStringLiteral("default")).trimmed().toLower();
    m_fontStyle = (fsRaw == QLatin1String("expressive")) ? QStringLiteral("expressive") : QStringLiteral("default");
    nest::theme::Tokens::instance()->setFontStyle(m_fontStyle);

    const QString lm = obj.value(QStringLiteral("languageMode")).toString(QStringLiteral("system"));
    I18n::instance()->setLanguageMode(lm);
    m_languageMode = I18n::instance()->languageMode();

    if (obj.contains(QStringLiteral("folderViewMode"))) {
        const QString fvm = obj.value(QStringLiteral("folderViewMode")).toString(QStringLiteral("global")).trimmed().toLower();
        m_folderViewMode = (fvm == QLatin1String("per_folder")) ? QStringLiteral("per_folder") : QStringLiteral("global");
    } else {
        m_folderViewMode = QStringLiteral("global");
    }
    m_smartViewEnabled = false;

    auto loadPrefObj = [](const QJsonValue& val, QVariantMap& target) {
        target.clear();
        if (!val.isObject())
            return;
        const QJsonObject fpObj = val.toObject();
        for (auto it = fpObj.constBegin(); it != fpObj.constEnd(); ++it) {
            if (!it.key().isEmpty() && it.value().isObject())
                target.insert(it.key(), it.value().toObject().toVariantMap());
        }
    };

    loadPrefObj(obj.value(QStringLiteral("pinnedFolderPrefs")), m_pinnedFolderPrefs);
    loadPrefObj(obj.value(QStringLiteral("perFolderPrefs")), m_perFolderPrefs);
    if (m_pinnedFolderPrefs.isEmpty() && m_perFolderPrefs.isEmpty() && obj.contains(QStringLiteral("folderPrefs"))) {
        if (m_folderViewMode == QLatin1String("per_folder"))
            loadPrefObj(obj.value(QStringLiteral("folderPrefs")), m_perFolderPrefs);
        else
            loadPrefObj(obj.value(QStringLiteral("folderPrefs")), m_pinnedFolderPrefs);
    }

    m_showFileExtensions = obj.value(QStringLiteral("showFileExtensions")).toBool(true);
    m_showFileTypeColumn = obj.value(QStringLiteral("showFileTypeColumn")).toBool(false);

    if (obj.contains(QStringLiteral("listColumns")) && obj.value(QStringLiteral("listColumns")).isArray()) {
        static const QStringList kValidCols = { QStringLiteral("size"), QStringLiteral("modified"), QStringLiteral("type") };
        QList<ListColumnConfig> loadedCols;
        QSet<QString> seenCols;
        const QJsonArray arr = obj.value(QStringLiteral("listColumns")).toArray();
        for (const QJsonValue& val : arr) {
            if (!val.isObject())
                continue;
            const QJsonObject entry = val.toObject();
            const QString id = entry.value(QStringLiteral("id")).toString();
            if (!kValidCols.contains(id) || seenCols.contains(id))
                continue;
            seenCols.insert(id);
            loadedCols.append({ id, entry.value(QStringLiteral("enabled")).toBool(true) });
        }
        for (const QString& req : kValidCols) {
            if (!seenCols.contains(req))
                loadedCols.append({ req, req != QLatin1String("type") });
        }
        if (!loadedCols.isEmpty())
            m_listColumns = loadedCols;
    } else {
        m_listColumns = {
            { QStringLiteral("size"), true },
            { QStringLiteral("modified"), true },
            { QStringLiteral("type"), m_showFileTypeColumn },
        };
    }
    for (const ListColumnConfig& c : std::as_const(m_listColumns)) {
        if (c.id == QLatin1String("type")) {
            m_showFileTypeColumn = c.enabled;
            break;
        }
    }

    m_treeViewEnabled = obj.value(QStringLiteral("treeViewEnabled")).toBool(false);
    m_singleClickOpen = obj.value(QStringLiteral("singleClickOpen")).toBool(false);
    const int rawGridScale = obj.value(QStringLiteral("gridScale")).toInt(100);
    m_gridScale = std::clamp(((rawGridScale + 5) / 10) * 10, 70, 160);
    const int rawListScale = obj.value(QStringLiteral("listScale")).toInt(100);
    m_listScale = std::clamp(((rawListScale + 5) / 10) * 10, 70, 160);
    m_showMediaBadges = obj.value(QStringLiteral("showMediaBadges")).toBool(true);
    m_showThumbnails = obj.value(QStringLiteral("showThumbnails")).toBool(true);
    if (obj.contains(QStringLiteral("windowControlsMode"))) {
        const QString wcm = obj.value(QStringLiteral("windowControlsMode")).toString();
        if (wcm == QLatin1String("none"))
            m_windowControlsMode = QStringLiteral("none");
        else if (wcm == QLatin1String("close_only"))
            m_windowControlsMode = QStringLiteral("close_only");
        else if (wcm == QLatin1String("full"))
            m_windowControlsMode = QStringLiteral("full");
        else
            m_windowControlsMode = nativeTilingWm() ? QStringLiteral("close_only") : QStringLiteral("full");
    } else if (obj.contains(QStringLiteral("showWindowControls"))) {
        m_windowControlsMode = obj.value(QStringLiteral("showWindowControls")).toBool(!nativeTilingWm())
            ? QStringLiteral("full") : QStringLiteral("close_only");
    } else {
        m_windowControlsMode = nativeTilingWm() ? QStringLiteral("close_only") : QStringLiteral("full");
    }

    m_bookmarkIcons.clear();
    if (obj.value(QStringLiteral("bookmarkIcons")).isObject()) {
        const QJsonObject biObj = obj.value(QStringLiteral("bookmarkIcons")).toObject();
        for (auto it = biObj.constBegin(); it != biObj.constEnd(); ++it) {
            const QString clean = QDir::cleanPath(it.key());
            const QString iconName = it.value().toString().trimmed();
            if (!clean.isEmpty() && !iconName.isEmpty())
                m_bookmarkIcons.insert(clean, iconName);
        }
    }

    const QString cipm = obj.value(QStringLiteral("clipboardImagePasteMode")).toString(QStringLiteral("auto"));
    m_clipboardImagePasteMode = (cipm == QLatin1String("prompt")) ? QStringLiteral("prompt") : QStringLiteral("auto");
    m_showItemBackground = obj.value(QStringLiteral("showItemBackground")).toBool(true);
    if (obj.contains(QStringLiteral("animationSpeed")))
        m_animationSpeed = std::clamp(obj.value(QStringLiteral("animationSpeed")).toDouble(1.0), 0.0, 2.0);
    else if (obj.contains(QStringLiteral("animationsEnabled")))
        m_animationSpeed = obj.value(QStringLiteral("animationsEnabled")).toBool(true) ? 1.0 : 0.0;
    else
        m_animationSpeed = 1.0;
    applyAnimationSpeedState();
    m_showClipboardBanner = obj.value(QStringLiteral("showClipboardBanner")).toBool(true);
    m_compactContextMenu = obj.value(QStringLiteral("compactContextMenu")).toBool(false);
    m_showPermanentDelete = obj.value(QStringLiteral("showPermanentDelete")).toBool(false);

    const QString acm = obj.value(QStringLiteral("appColorMode")).toString(QStringLiteral("system"));
    m_appColorMode = (acm == QLatin1String("custom")) ? QStringLiteral("custom") : QStringLiteral("system");
    const QString cah = obj.value(QStringLiteral("customAccentHex")).toString(QStringLiteral("#4285f4"));
    const QColor parsedHex(cah.startsWith(QLatin1Char('#')) ? cah : (QLatin1Char('#') + cah));
    m_customAccentHex = parsedHex.isValid() ? parsedHex.name(QColor::HexRgb).toLower() : QStringLiteral("#4285f4");
    nest::theme::Colours::instance()->setAppColorMode(m_appColorMode);
    nest::theme::Colours::instance()->setCustomAccentHex(m_customAccentHex);

    m_resumeAudioAfterVideo = obj.value(QStringLiteral("resumeAudioAfterVideo")).toBool(false);
    m_mediaVolume = std::clamp(obj.value(QStringLiteral("mediaVolume")).toDouble(1.0), 0.0, 1.0);
    const QString wm = obj.value(QStringLiteral("windowMode")).toString(QStringLiteral("balanced"));
    m_windowMode = (wm == QLatin1String("single") || wm == QLatin1String("multi")) ? wm : QStringLiteral("balanced");
    const QString apv = obj.value(QStringLiteral("audioPlayerView")).toString(QStringLiteral("full"));
    m_audioPlayerView = (apv == QLatin1String("dock")) ? QStringLiteral("dock") : QStringLiteral("full");
    const bool legacyBuiltInTerm = obj.value(QStringLiteral("builtInTerminalEnabled")).toBool(false);
    if (obj.contains(QStringLiteral("terminalApp"))) {
        const QString ta = obj.value(QStringLiteral("terminalApp")).toString().trimmed();
        m_terminalApp = ta.isEmpty() ? QStringLiteral("auto") : ta;
    } else {
        m_terminalApp = legacyBuiltInTerm ? QStringLiteral("nest") : QStringLiteral("auto");
    }
    m_builtInTerminalEnabled = (m_terminalApp == QLatin1String("nest"));
    m_showSidebarSettingsButton = true;
    const QString ssp = obj.value(QStringLiteral("sidebarSettingsPosition")).toString(QStringLiteral("bottom"));
    m_sidebarSettingsPosition = (ssp == QLatin1String("top")) ? QStringLiteral("top") : QStringLiteral("bottom");
    const QString sbm = obj.value(QStringLiteral("sidebarMode")).toString(QStringLiteral("fixed"));
    m_sidebarMode = (sbm == QLatin1String("auto_hide")) ? QStringLiteral("auto_hide") : QStringLiteral("fixed");
    m_sidebarWidth = std::clamp(obj.value(QStringLiteral("sidebarWidth")).toInt(245), 48, 360);
    m_showTabBar = true;
    m_autoHideTabBar = obj.value(QStringLiteral("autoHideTabBar")).toBool(true);
    m_transferTabsOnClose = obj.value(QStringLiteral("transferTabsOnClose")).toBool(false);
    const QString vom = obj.value(QStringLiteral("viewerOpenMode")).toString(QStringLiteral("current_tab"));
    m_viewerOpenMode = (vom == QLatin1String("new_tab")) ? QStringLiteral("new_tab") : QStringLiteral("current_tab");
    m_pauseMediaOnTabSwitch = obj.value(QStringLiteral("pauseMediaOnTabSwitch")).toBool(false);
    m_allowSimultaneousAudio = obj.value(QStringLiteral("allowSimultaneousAudio")).toBool(true);
    m_showDuplicateAction = obj.value(QStringLiteral("showDuplicateAction")).toBool(false);
    m_showCreateSymlinkAction = obj.value(QStringLiteral("showCreateSymlinkAction")).toBool(true);
    m_showSelectionBar = obj.value(QStringLiteral("showSelectionBar")).toBool(true);
    m_showNotificationsBar = obj.value(QStringLiteral("showNotificationsBar")).toBool(true);
    m_showListColumnHeader = obj.value(QStringLiteral("showListColumnHeader")).toBool(true);
    m_lastPickerOpenDir = obj.value(QStringLiteral("lastPickerOpenDir")).toString().trimmed();
    m_lastPickerSaveDir = obj.value(QStringLiteral("lastPickerSaveDir")).toString().trimmed();
    m_ignoreDefaultViewerInExplorer = obj.value(QStringLiteral("ignoreDefaultViewerInExplorer")).toBool(false);
    const QString dsm = obj.value(QStringLiteral("driveSpaceMode")).toString(QStringLiteral("used")).trimmed().toLower();
    m_driveSpaceMode = (dsm == QLatin1String("free")) ? QStringLiteral("free") : QStringLiteral("used");
    auto readStrList = [&obj](const QString& key) {
        QStringList out;
        if (obj.contains(key) && obj.value(key).isArray()) {
            const QJsonArray arr = obj.value(key).toArray();
            for (const QJsonValue& v : arr) {
                const QString s = v.toString().trimmed();
                if (!s.isEmpty() && !out.contains(s))
                    out.append(s);
            }
        }
        return out;
    };
    m_disabledDriveIds = readStrList(QStringLiteral("disabledDriveIds"));
    m_removedDriveIds = readStrList(QStringLiteral("removedDriveIds"));
    m_revealedDriveIds = readStrList(QStringLiteral("revealedDriveIds"));
    m_driveOrder = readStrList(QStringLiteral("driveOrder"));
    m_scrollSpeed = std::clamp(obj.value(QStringLiteral("scrollSpeed")).toDouble(1.0), 0.5, 2.5);
    const QString pp = obj.value(QStringLiteral("performanceProfile")).toString(QStringLiteral("normal")).trimmed().toLower();
    m_performanceProfile = (pp == QLatin1String("low_memory")) ? QStringLiteral("low_memory") : QStringLiteral("normal");
    applyPerformanceProfile();

    if (obj.contains(QStringLiteral("iconThemeScope"))) {
        const QString sc = obj.value(QStringLiteral("iconThemeScope")).toString(QStringLiteral("none"));
        m_iconThemeScope = (sc == QLatin1String("nest") || sc == QLatin1String("system")) ? sc : QStringLiteral("none");
    } else {
        const bool sysIsNest = IconProvider::detectSystemIconTheme().compare(QStringLiteral("Nest"), Qt::CaseInsensitive) == 0;
        m_iconThemeScope = sysIsNest ? QStringLiteral("system") : QStringLiteral("none");
    }
    IconProvider::setForceNestTheme(m_iconThemeScope != QLatin1String("none"));
    m_isNestIconThemeActive = (m_iconThemeScope != QLatin1String("none")) || IconProvider::isNestIconThemeActive();

    m_shortcutOverrides.clear();
    if (obj.contains(QStringLiteral("shortcuts")) && obj.value(QStringLiteral("shortcuts")).isObject()) {
        const QJsonObject scObj = obj.value(QStringLiteral("shortcuts")).toObject();
        for (auto it = scObj.constBegin(); it != scObj.constEnd(); ++it) {
            if (!it.key().isEmpty() && it.value().isString())
                m_shortcutOverrides.insert(it.key(), it.value().toString());
        }
    }

    const int fileSidebarSchema = obj.value(QStringLiteral("sidebarSchema")).toInt(1);
    if (obj.contains(QStringLiteral("sidebarPlaces")) && obj.value(QStringLiteral("sidebarPlaces")).isArray()) {
        QList<SidebarPlaceConfig> loaded;
        QSet<QString> seen;
        const QStringList& validIds = allStandardPlaceIds();
        const QJsonArray arr = obj.value(QStringLiteral("sidebarPlaces")).toArray();
        for (const QJsonValue& val : arr) {
            if (!val.isObject())
                continue;
            const QJsonObject entry = val.toObject();
            const QString id = entry.value(QStringLiteral("id")).toString();
            if (!validIds.contains(id) || seen.contains(id))
                continue;
            seen.insert(id);
            loaded.append({ id, entry.value(QStringLiteral("enabled")).toBool(true) });
        }
        if (!loaded.isEmpty()) {
            if (fileSidebarSchema < 2 && !seen.contains(QStringLiteral("recent"))) {
                int insertIdx = 0;
                for (int i = 0; i < loaded.size(); ++i) {
                    if (loaded.at(i).id == QLatin1String("home")) {
                        insertIdx = i + 1;
                        break;
                    }
                }
                loaded.insert(insertIdx, { QStringLiteral("recent"), true });
            }
            m_sidebarPlaces = loaded;
        }
    }
    m_sidebarSchema = 2;

    m_mimeDefaults.clear();
    if (obj.contains(QStringLiteral("mimeDefaults")) && obj.value(QStringLiteral("mimeDefaults")).isObject()) {
        const QJsonObject md = obj.value(QStringLiteral("mimeDefaults")).toObject();
        for (auto it = md.constBegin(); it != md.constEnd(); ++it) {
            const QString handler = it.value().toString();
            if (!it.key().isEmpty() && !handler.isEmpty())
                m_mimeDefaults.insert(it.key(), handler);
        }
    }
}

void AppController::saveSettings() const {
    const QString fp = settingsFilePath();
    QDir().mkpath(QFileInfo(fp).absolutePath());
    QSaveFile file(fp);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;

    QJsonObject obj;
    obj.insert(QStringLiteral("windowWidth"), m_windowWidth);
    obj.insert(QStringLiteral("windowHeight"), m_windowHeight);
    obj.insert(QStringLiteral("defaultViewMode"), m_defaultViewMode);
    obj.insert(QStringLiteral("defaultSortField"), m_defaultSortField);
    obj.insert(QStringLiteral("defaultSortOrder"), m_defaultSortOrder);
    obj.insert(QStringLiteral("showHidden"), m_showHidden);
    obj.insert(QStringLiteral("foldersFirst"), m_foldersFirst);
    obj.insert(QStringLiteral("themeMode"), m_themeMode);
    obj.insert(QStringLiteral("themeContrast"), m_themeContrast);
    obj.insert(QStringLiteral("useCaelestiaTheme"), m_useCaelestiaTheme);
    if (m_hasThemeVariantSetting)
        obj.insert(QStringLiteral("themeVariant"), m_themeVariant);
    obj.insert(QStringLiteral("pickerWindowMode"), m_pickerWindowMode);
    obj.insert(QStringLiteral("saveSession"), m_saveSession);
    if (!m_sessionTabs.isEmpty()) {
        obj.insert(QStringLiteral("sessionTabs"), QJsonArray::fromVariantList(m_sessionTabs));
        obj.insert(QStringLiteral("sessionActiveIndex"), m_sessionActiveIndex);
    }
    if (m_hasTransparencyOverride)
        obj.insert(QStringLiteral("transparencyEnabled"), m_transparencyEnabled);
    obj.insert(QStringLiteral("uiScale"), m_uiScale);
    obj.insert(QStringLiteral("fontStyle"), m_fontStyle);
    obj.insert(QStringLiteral("languageMode"), m_languageMode);
    obj.insert(QStringLiteral("folderViewMode"), m_folderViewMode);
    auto savePrefObj = [&obj](const QString& key, const QVariantMap& map) {
        if (map.isEmpty())
            return;
        QJsonObject fpObj;
        for (auto it = map.constBegin(); it != map.constEnd(); ++it)
            fpObj.insert(it.key(), QJsonObject::fromVariantMap(it.value().toMap()));
        obj.insert(key, fpObj);
    };
    savePrefObj(QStringLiteral("pinnedFolderPrefs"), m_pinnedFolderPrefs);
    savePrefObj(QStringLiteral("perFolderPrefs"), m_perFolderPrefs);
    obj.insert(QStringLiteral("showFileExtensions"), m_showFileExtensions);
    obj.insert(QStringLiteral("showFileTypeColumn"), m_showFileTypeColumn);
    {
        QJsonArray colsArr;
        for (const ListColumnConfig& lc : std::as_const(m_listColumns)) {
            QJsonObject entry;
            entry.insert(QStringLiteral("id"), lc.id);
            entry.insert(QStringLiteral("enabled"), lc.enabled);
            colsArr.append(entry);
        }
        obj.insert(QStringLiteral("listColumns"), colsArr);
    }
    obj.insert(QStringLiteral("treeViewEnabled"), m_treeViewEnabled);
    obj.insert(QStringLiteral("singleClickOpen"), m_singleClickOpen);
    obj.insert(QStringLiteral("gridScale"), m_gridScale);
    obj.insert(QStringLiteral("listScale"), m_listScale);
    obj.insert(QStringLiteral("showMediaBadges"), m_showMediaBadges);
    obj.insert(QStringLiteral("showThumbnails"), m_showThumbnails);
    obj.insert(QStringLiteral("showWindowControls"), m_windowControlsMode == QLatin1String("full"));
    obj.insert(QStringLiteral("windowControlsMode"), m_windowControlsMode);
    if (!m_bookmarkIcons.isEmpty()) {
        QJsonObject biObj;
        for (auto it = m_bookmarkIcons.constBegin(); it != m_bookmarkIcons.constEnd(); ++it) {
            const QString val = it.value().toString().trimmed();
            if (!val.isEmpty())
                biObj.insert(it.key(), val);
        }
        if (!biObj.isEmpty())
            obj.insert(QStringLiteral("bookmarkIcons"), biObj);
    }
    obj.insert(QStringLiteral("clipboardImagePasteMode"), m_clipboardImagePasteMode);
    obj.insert(QStringLiteral("showItemBackground"), m_showItemBackground);
    obj.insert(QStringLiteral("animationsEnabled"), m_animationsEnabled);
    obj.insert(QStringLiteral("animationSpeed"), m_animationSpeed);
    obj.insert(QStringLiteral("showClipboardBanner"), m_showClipboardBanner);
    obj.insert(QStringLiteral("compactContextMenu"), m_compactContextMenu);
    obj.insert(QStringLiteral("showPermanentDelete"), m_showPermanentDelete);
    obj.insert(QStringLiteral("appColorMode"), m_appColorMode);
    obj.insert(QStringLiteral("customAccentHex"), m_customAccentHex);
    obj.insert(QStringLiteral("resumeAudioAfterVideo"), m_resumeAudioAfterVideo);
    obj.insert(QStringLiteral("mediaVolume"), m_mediaVolume);
    obj.insert(QStringLiteral("windowMode"), m_windowMode);
    obj.insert(QStringLiteral("audioPlayerView"), m_audioPlayerView);
    obj.insert(QStringLiteral("terminalApp"), m_terminalApp);
    obj.insert(QStringLiteral("builtInTerminalEnabled"), m_builtInTerminalEnabled);
    obj.insert(QStringLiteral("sidebarSettingsPosition"), m_sidebarSettingsPosition);
    obj.insert(QStringLiteral("sidebarMode"), m_sidebarMode);
    obj.insert(QStringLiteral("sidebarWidth"), m_sidebarWidth);
    obj.insert(QStringLiteral("showDuplicateAction"), m_showDuplicateAction);
    obj.insert(QStringLiteral("showCreateSymlinkAction"), m_showCreateSymlinkAction);
    obj.insert(QStringLiteral("showSelectionBar"), m_showSelectionBar);
    obj.insert(QStringLiteral("showNotificationsBar"), m_showNotificationsBar);
    obj.insert(QStringLiteral("showListColumnHeader"), m_showListColumnHeader);
    if (!m_lastPickerOpenDir.isEmpty())
        obj.insert(QStringLiteral("lastPickerOpenDir"), m_lastPickerOpenDir);
    if (!m_lastPickerSaveDir.isEmpty())
        obj.insert(QStringLiteral("lastPickerSaveDir"), m_lastPickerSaveDir);
    obj.insert(QStringLiteral("autoHideTabBar"), m_autoHideTabBar);
    obj.insert(QStringLiteral("transferTabsOnClose"), m_transferTabsOnClose);
    obj.insert(QStringLiteral("viewerOpenMode"), m_viewerOpenMode);
    obj.insert(QStringLiteral("pauseMediaOnTabSwitch"), m_pauseMediaOnTabSwitch);
    obj.insert(QStringLiteral("allowSimultaneousAudio"), m_allowSimultaneousAudio);
    obj.insert(QStringLiteral("ignoreDefaultViewerInExplorer"), m_ignoreDefaultViewerInExplorer);
    obj.insert(QStringLiteral("driveSpaceMode"), m_driveSpaceMode);
    if (!m_disabledDriveIds.isEmpty())
        obj.insert(QStringLiteral("disabledDriveIds"), QJsonArray::fromStringList(m_disabledDriveIds));
    if (!m_removedDriveIds.isEmpty())
        obj.insert(QStringLiteral("removedDriveIds"), QJsonArray::fromStringList(m_removedDriveIds));
    if (!m_revealedDriveIds.isEmpty())
        obj.insert(QStringLiteral("revealedDriveIds"), QJsonArray::fromStringList(m_revealedDriveIds));
    if (!m_driveOrder.isEmpty())
        obj.insert(QStringLiteral("driveOrder"), QJsonArray::fromStringList(m_driveOrder));
    obj.insert(QStringLiteral("scrollSpeed"), m_scrollSpeed);
    obj.insert(QStringLiteral("performanceProfile"), m_performanceProfile);
    obj.insert(QStringLiteral("iconThemeScope"), m_iconThemeScope);
    if (!m_shortcutOverrides.isEmpty()) {
        QJsonObject scObj;
        for (auto it = m_shortcutOverrides.constBegin(); it != m_shortcutOverrides.constEnd(); ++it)
            scObj.insert(it.key(), it.value());
        obj.insert(QStringLiteral("shortcuts"), scObj);
    }
    obj.insert(QStringLiteral("sidebarSchema"), m_sidebarSchema);

    QJsonArray placesArr;
    for (const SidebarPlaceConfig& sp : m_sidebarPlaces) {
        QJsonObject entry;
        entry.insert(QStringLiteral("id"), sp.id);
        entry.insert(QStringLiteral("enabled"), sp.enabled);
        placesArr.append(entry);
    }
    obj.insert(QStringLiteral("sidebarPlaces"), placesArr);

    if (!m_mimeDefaults.isEmpty()) {
        QJsonObject md;
        for (auto it = m_mimeDefaults.constBegin(); it != m_mimeDefaults.constEnd(); ++it)
            md.insert(it.key(), it.value());
        obj.insert(QStringLiteral("mimeDefaults"), md);
    }

    m_lastSelfSaveMs = QDateTime::currentMSecsSinceEpoch();
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.commit();
    m_lastSelfSaveMs = QDateTime::currentMSecsSinceEpoch();
    if (m_settingsWatcher && QFileInfo::exists(fp) && !m_settingsWatcher->files().contains(fp))
        m_settingsWatcher->addPath(fp);
}

void AppController::setWindowWidth(int w) {
    const int clamped = std::clamp(w, 520, 3840);
    if (m_windowWidth == clamped)
        return;
    m_windowWidth = clamped;
    saveSettings();
    emit settingsChanged();
}

void AppController::setWindowHeight(int h) {
    const int clamped = std::clamp(h, 400, 2160);
    if (m_windowHeight == clamped)
        return;
    m_windowHeight = clamped;
    saveSettings();
    emit settingsChanged();
}

void AppController::setDefaultViewMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("list")) ? QStringLiteral("list") : QStringLiteral("grid");
    if (m_defaultViewMode == norm)
        return;
    m_defaultViewMode = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowHidden(bool v) {
    if (m_showHidden == v)
        return;
    m_showHidden = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setFoldersFirst(bool v) {
    if (m_foldersFirst == v)
        return;
    m_foldersFirst = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setThemeMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("light") || mode == QLatin1String("dark"))
                             ? mode
                             : QStringLiteral("system");
    if (m_themeMode == norm)
        return;
    m_themeMode = norm;
    nest::theme::Colours::instance()->setThemeMode(norm);
    saveSettings();
    emit settingsChanged();
}

void AppController::setThemeVariant(const QString& variant) {
    const QString trimmed = variant.trimmed();
    const QString low = trimmed.toLower();
    QString norm;
    if (low == QLatin1String("system"))
        norm = QStringLiteral("tonalspot");
    else if (low == QLatin1String("caelestia"))
        norm = QStringLiteral("caelestia");
    else if (trimmed.startsWith(QLatin1String("plugin:")))
        norm = trimmed;
    else
        norm = nest::theme::normalizeM3VariantName(trimmed);
    m_hasThemeVariantSetting = true;
    const bool nextCaelestia = (norm == QLatin1String("caelestia"));
    const bool changed = (m_themeVariant != norm) || (m_useCaelestiaTheme != nextCaelestia);
    m_themeVariant = norm;
    m_useCaelestiaTheme = nextCaelestia;
    nest::theme::Colours::instance()->setThemeVariant(norm);
    saveSettings();
    if (changed)
        emit settingsChanged();
}

void AppController::setThemeContrast(const QString& contrast) {
    const QString norm = nest::theme::normalizeM3ContrastName(contrast);
    if (m_themeContrast == norm)
        return;
    m_themeContrast = norm;
    nest::theme::Colours::instance()->setThemeContrast(norm);
    saveSettings();
    emit settingsChanged();
}

void AppController::setUseCaelestiaTheme(bool enabled) {
    if (enabled) {
        setThemeVariant(QStringLiteral("caelestia"));
    } else if (m_themeVariant == QLatin1String("caelestia")) {
        setThemeVariant(QStringLiteral("tonalspot"));
    }
}

void AppController::setPickerWindowMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("tiled")) ? QStringLiteral("tiled") : QStringLiteral("floating");
    if (m_pickerWindowMode == norm)
        return;
    m_pickerWindowMode = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setSaveSession(bool v) {
    if (m_saveSession == v)
        return;
    m_saveSession = v;
    if (!m_saveSession) {
        m_sessionTabs.clear();
        m_sessionActiveIndex = 0;
    }
    saveSettings();
    emit settingsChanged();
}

void AppController::saveSessionState(const QVariantList& tabs, int activeIndex) {
    if (!m_saveSession || tabs.isEmpty())
        return;
    const int idx = std::max(0, activeIndex);
    if (m_sessionTabs == tabs && m_sessionActiveIndex == idx)
        return;
    m_sessionTabs = tabs;
    m_sessionActiveIndex = idx;
    saveSettings();
}

QVariantMap AppController::loadSessionState() const {
    return {
        { QStringLiteral("tabs"), m_sessionTabs },
        { QStringLiteral("activeIndex"), m_sessionActiveIndex },
    };
}

bool AppController::transparencyEnabled() const {
    return m_hasTransparencyOverride ? m_transparencyEnabled : nest::theme::Tokens::instance()->transparency()->enabled();
}

void AppController::setTransparencyEnabled(bool v) {
    if (m_hasTransparencyOverride && m_transparencyEnabled == v)
        return;
    m_hasTransparencyOverride = true;
    m_transparencyEnabled = v;
    nest::theme::Tokens::instance()->transparency()->setUserOverride(v);
    saveSettings();
    emit settingsChanged();
}

void AppController::setUiScale(int v) {
    const int snapped = std::clamp(((v + 2) / 5) * 5, 85, 130);
    if (m_uiScale == snapped)
        return;
    m_uiScale = snapped;
    nest::theme::Tokens::instance()->setUiScale(static_cast<qreal>(snapped) / 100.0);
    m_deferredSaveTimer.start();
    emit settingsChanged();
}

void AppController::setFontStyle(const QString& v) {
    const QString norm = (v.trimmed().toLower() == QLatin1String("expressive"))
        ? QStringLiteral("expressive")
        : QStringLiteral("default");
    if (m_fontStyle == norm)
        return;
    m_fontStyle = norm;
    nest::theme::Tokens::instance()->setFontStyle(m_fontStyle);
    saveSettings();
    emit settingsChanged();
}

void AppController::setLanguageMode(const QString& mode) {
    I18n::instance()->setLanguageMode(mode);
    const QString norm = I18n::instance()->languageMode();
    if (m_languageMode == norm)
        return;
    m_languageMode = norm;
    saveSettings();
    emit settingsChanged();
    trimMemory();
}

void AppController::setSmartViewEnabled(bool v) {
    Q_UNUSED(v)
    setFolderViewMode(QStringLiteral("global"));
}

void AppController::setShowFileExtensions(bool v) {
    if (m_showFileExtensions == v)
        return;
    m_showFileExtensions = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowFileTypeColumn(bool v) {
    for (int i = 0; i < m_listColumns.size(); ++i) {
        if (m_listColumns.at(i).id == QLatin1String("type")) {
            setListColumnEnabled(i, v);
            return;
        }
    }
    if (m_showFileTypeColumn == v)
        return;
    m_showFileTypeColumn = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowWindowControls(bool v) {
    setWindowControlsMode(v ? QStringLiteral("full") : QStringLiteral("close_only"));
}

void AppController::setWindowControlsMode(const QString& mode) {
    QString norm = QStringLiteral("full");
    if (mode == QLatin1String("none"))
        norm = QStringLiteral("none");
    else if (mode == QLatin1String("close_only"))
        norm = QStringLiteral("close_only");
    if (m_windowControlsMode == norm)
        return;
    m_windowControlsMode = norm;
    saveSettings();
    emit settingsChanged();
}

QString AppController::bookmarkIcon(const QString& path) const {
    const QString clean = QDir::cleanPath(path);
    return m_bookmarkIcons.value(clean).toString();
}

void AppController::setBookmarkIcon(const QString& path, const QString& iconName) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty())
        return;
    const QString trimmed = iconName.trimmed();
    const QString prev = m_bookmarkIcons.value(clean).toString();
    if (prev == trimmed)
        return;
    if (trimmed.isEmpty())
        m_bookmarkIcons.remove(clean);
    else
        m_bookmarkIcons.insert(clean, trimmed);
    saveSettings();
    emit bookmarkIconsChanged();
}

void AppController::setClipboardImagePasteMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("prompt")) ? QStringLiteral("prompt") : QStringLiteral("auto");
    if (m_clipboardImagePasteMode == norm)
        return;
    m_clipboardImagePasteMode = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowItemBackground(bool v) {
    if (m_showItemBackground == v)
        return;
    m_showItemBackground = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::applyAnimationSpeedState() {
    const qreal clamped = std::clamp(m_animationSpeed, 0.0, 2.0);
    if (clamped <= 0.001) {
        m_animationSpeed = 0.0;
        m_animationsEnabled = false;
        nest::theme::Tokens::instance()->setAnimationsEnabled(false);
        nest::theme::Tokens::instance()->anim()->durations()->setScale(0.0);
    } else {
        m_animationSpeed = clamped;
        m_animationsEnabled = true;
        nest::theme::Tokens::instance()->setAnimationsEnabled(true);
        nest::theme::Tokens::instance()->anim()->durations()->setScale(1.0 / clamped);
    }
}

void AppController::setAnimationSpeed(qreal speed) {
    const qreal clamped = std::clamp(speed, 0.0, 2.0);
    const qreal normalized = (clamped <= 0.001) ? 0.0 : clamped;
    if (qFuzzyCompare(1.0 + m_animationSpeed, 1.0 + normalized))
        return;
    m_animationSpeed = normalized;
    applyAnimationSpeedState();
    saveSettings();
    emit settingsChanged();
}

void AppController::setAnimationsEnabled(bool v) {
    setAnimationSpeed(v ? 1.0 : 0.0);
}

void AppController::setShowClipboardBanner(bool v) {
    if (m_showClipboardBanner == v)
        return;
    m_showClipboardBanner = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setCompactContextMenu(bool v) {
    if (m_compactContextMenu == v)
        return;
    m_compactContextMenu = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowPermanentDelete(bool v) {
    if (m_showPermanentDelete == v)
        return;
    m_showPermanentDelete = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setAppColorMode(const QString& mode) {
    const QString norm = (mode.trimmed().toLower() == QLatin1String("custom")) ? QStringLiteral("custom") : QStringLiteral("system");
    if (m_appColorMode == norm)
        return;
    m_appColorMode = norm;
    nest::theme::Colours::instance()->setAppColorMode(norm);
    saveSettings();
    emit settingsChanged();
}

void AppController::setCustomAccentHex(const QString& hex) {
    QString clean = hex.trimmed();
    if (!clean.startsWith(QLatin1Char('#')))
        clean.prepend(QLatin1Char('#'));
    const QColor c(clean);
    if (!c.isValid())
        return;
    const QString norm = c.name(QColor::HexRgb).toLower();
    const bool changed = (m_customAccentHex != norm);
    m_customAccentHex = norm;
    nest::theme::Colours::instance()->setCustomAccentHex(norm);
    saveSettings();
    if (changed)
        emit settingsChanged();
}

void AppController::setResumeAudioAfterVideo(bool v) {
    if (m_resumeAudioAfterVideo == v)
        return;
    m_resumeAudioAfterVideo = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setMediaVolume(double v) {
    const double clamped = std::clamp(v, 0.0, 1.0);
    if (qFuzzyCompare(1.0 + m_mediaVolume, 1.0 + clamped))
        return;
    m_mediaVolume = clamped;
    emit mediaVolumeChanged();
    m_deferredSaveTimer.start();
}

void AppController::setWindowMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("single") || mode == QLatin1String("multi"))
        ? mode : QStringLiteral("balanced");
    if (m_windowMode == norm)
        return;
    m_windowMode = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setAudioPlayerView(const QString& mode) {
    const QString norm = (mode == QLatin1String("full")) ? QStringLiteral("full") : QStringLiteral("dock");
    if (m_audioPlayerView == norm)
        return;
    m_audioPlayerView = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setTerminalApp(const QString& app) {
    const QString trimmed = app.trimmed();
    const QString norm = trimmed.isEmpty() ? QStringLiteral("auto") : trimmed;
    const bool builtIn = (norm == QLatin1String("nest"));
    if (m_terminalApp == norm && m_builtInTerminalEnabled == builtIn)
        return;
    m_terminalApp = norm;
    m_builtInTerminalEnabled = builtIn;
    saveSettings();
    emit settingsChanged();
}

void AppController::setBuiltInTerminalEnabled(bool v) {
    setTerminalApp(v ? QStringLiteral("nest")
                     : (m_terminalApp == QLatin1String("nest") ? QStringLiteral("auto") : m_terminalApp));
}

QVariantList AppController::availableTerminals() const {
    return MimeApps::detectInstalledTerminals();
}

QString AppController::autoDetectedTerminalName() const {
    return MimeApps::detectAutoTerminalName();
}

void AppController::setShowSidebarSettingsButton(bool v) {
    Q_UNUSED(v);
    m_showSidebarSettingsButton = true;
}

void AppController::setSidebarSettingsPosition(const QString& pos) {
    const QString norm = (pos == QLatin1String("top")) ? QStringLiteral("top") : QStringLiteral("bottom");
    if (m_sidebarSettingsPosition == norm)
        return;
    m_sidebarSettingsPosition = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setSidebarMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("auto_hide")) ? QStringLiteral("auto_hide") : QStringLiteral("fixed");
    if (m_sidebarMode == norm)
        return;
    m_sidebarMode = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowTabBar(bool v) {
    Q_UNUSED(v);
    m_showTabBar = true;
}

void AppController::setDefaultSortField(int field) {
    const int norm = std::clamp(field, 0, 3);
    if (m_defaultSortField == norm)
        return;
    m_defaultSortField = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setDefaultSortOrder(int order) {
    const int norm = std::clamp(order, 0, 1);
    if (m_defaultSortOrder == norm)
        return;
    m_defaultSortOrder = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setAutoHideTabBar(bool v) {
    if (m_autoHideTabBar == v)
        return;
    m_autoHideTabBar = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setTransferTabsOnClose(bool v) {
    if (m_transferTabsOnClose == v)
        return;
    m_transferTabsOnClose = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setViewerOpenMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("new_tab")) ? QStringLiteral("new_tab") : QStringLiteral("current_tab");
    if (m_viewerOpenMode == norm)
        return;
    m_viewerOpenMode = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setPauseMediaOnTabSwitch(bool v) {
    if (m_pauseMediaOnTabSwitch == v)
        return;
    m_pauseMediaOnTabSwitch = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setSidebarWidth(int w) {
    const int norm = std::clamp(w, 48, 360);
    if (m_sidebarWidth == norm)
        return;
    m_sidebarWidth = norm;
    saveSettings();
    emit settingsChanged();
}

void AppController::setAllowSimultaneousAudio(bool v) {
    if (m_allowSimultaneousAudio == v)
        return;
    m_allowSimultaneousAudio = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowDuplicateAction(bool v) {
    if (m_showDuplicateAction == v)
        return;
    m_showDuplicateAction = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowCreateSymlinkAction(bool v) {
    if (m_showCreateSymlinkAction == v)
        return;
    m_showCreateSymlinkAction = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowSelectionBar(bool v) {
    if (m_showSelectionBar == v)
        return;
    m_showSelectionBar = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowNotificationsBar(bool v) {
    if (m_showNotificationsBar == v)
        return;
    m_showNotificationsBar = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowListColumnHeader(bool v) {
    if (m_showListColumnHeader == v)
        return;
    m_showListColumnHeader = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setLastPickerOpenDir(const QString& dir) {
    const QString clean = QDir::cleanPath(dir.trimmed());
    if (clean.isEmpty() || !QFileInfo(clean).isDir() || m_lastPickerOpenDir == clean)
        return;
    m_lastPickerOpenDir = clean;
    saveSettings();
    emit settingsChanged();
}

void AppController::setLastPickerSaveDir(const QString& dir) {
    const QString clean = QDir::cleanPath(dir.trimmed());
    if (clean.isEmpty() || !QFileInfo(clean).isDir() || m_lastPickerSaveDir == clean)
        return;
    m_lastPickerSaveDir = clean;
    saveSettings();
    emit settingsChanged();
}

bool AppController::hasPkexec() const {
    return !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty();
}

void AppController::setIgnoreDefaultViewerInExplorer(bool v) {
    if (m_ignoreDefaultViewerInExplorer == v)
        return;
    m_ignoreDefaultViewerInExplorer = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setScrollSpeed(qreal v) {
    const qreal clamped = std::clamp(std::round(v * 20.0) / 20.0, 0.5, 2.5);
    if (qFuzzyCompare(m_scrollSpeed + 1.0, clamped + 1.0))
        return;
    m_scrollSpeed = clamped;
    saveSettings();
    emit settingsChanged();
}

int AppController::componentUnloadDelayMs() const {
    return (m_performanceProfile == QLatin1String("low_memory")) ? 1500 : 45000;
}

void AppController::applyPerformanceProfile() {
    if (m_performanceProfile == QLatin1String("low_memory")) {
        ThumbnailProvider::setMaxCacheBytes(3 * 1024 * 1024);
        QPixmapCache::setCacheLimit(2048);
        trimMemory();
    } else {
        ThumbnailProvider::setMaxCacheBytes(8 * 1024 * 1024);
        QPixmapCache::setCacheLimit(8192);
    }
}

void AppController::setPerformanceProfile(const QString& profile) {
    const QString clean = profile.trimmed().toLower();
    const QString norm = (clean == QLatin1String("low_memory")) ? QStringLiteral("low_memory") : QStringLiteral("normal");
    if (m_performanceProfile == norm)
        return;
    m_performanceProfile = norm;
    applyPerformanceProfile();
    saveSettings();
    emit settingsChanged();
}

void AppController::setFolderViewMode(const QString& mode) {
    const QString clean = mode.trimmed().toLower();
    const QString norm = (clean == QLatin1String("per_folder")) ? QStringLiteral("per_folder") : QStringLiteral("global");
    if (m_folderViewMode == norm && !m_smartViewEnabled)
        return;
    m_folderViewMode = norm;
    m_smartViewEnabled = false;
    saveSettings();
    emit settingsChanged();
}

static QString normalizePrefPath(const QString& path) {
    const QString t = path.trimmed();
    if (t.isEmpty())
        return {};
    if (t.startsWith(QLatin1String("trash://")) || t.startsWith(QLatin1String("recent://")) ||
        t.startsWith(QLatin1String("archive://"))) {
        return t;
    }
    return QDir::cleanPath(t);
}

bool AppController::hasFolderPref(const QString& path, bool perFolderScope) const {
    const QString key = normalizePrefPath(path);
    const QVariantMap& map = perFolderScope ? m_perFolderPrefs : m_pinnedFolderPrefs;
    return !key.isEmpty() && map.contains(key);
}

QVariantMap AppController::folderPref(const QString& path, bool perFolderScope) const {
    const QString key = normalizePrefPath(path);
    if (key.isEmpty())
        return {};
    const QVariantMap& map = perFolderScope ? m_perFolderPrefs : m_pinnedFolderPrefs;
    return map.value(key).toMap();
}

void AppController::setFolderPref(const QString& path, const QVariantMap& pref, bool perFolderScope) {
    const QString key = normalizePrefPath(path);
    if (key.isEmpty())
        return;
    QVariantMap& map = perFolderScope ? m_perFolderPrefs : m_pinnedFolderPrefs;
    map.insert(key, pref);
    saveSettings();
    emit folderPrefsChanged();
}

void AppController::removeFolderPref(const QString& path, bool perFolderScope) {
    const QString key = normalizePrefPath(path);
    QVariantMap& map = perFolderScope ? m_perFolderPrefs : m_pinnedFolderPrefs;
    if (key.isEmpty() || !map.contains(key))
        return;
    map.remove(key);
    saveSettings();
    emit folderPrefsChanged();
}

QVariantList AppController::listColumnsConfig() const {
    const auto* tr = I18n::instance();
    QVariantList out;
    out.reserve(m_listColumns.size());
    for (const ListColumnConfig& c : m_listColumns) {
        QString labelKey = QStringLiteral("col_size");
        QString icon = QStringLiteral("straighten");
        if (c.id == QLatin1String("modified")) {
            labelKey = QStringLiteral("col_modified");
            icon = QStringLiteral("schedule");
        } else if (c.id == QLatin1String("type")) {
            labelKey = QStringLiteral("col_type");
            icon = QStringLiteral("category");
        }
        out.append(QVariantMap{
            { QStringLiteral("id"), c.id },
            { QStringLiteral("label"), tr->tr(labelKey) },
            { QStringLiteral("icon"), icon },
            { QStringLiteral("enabled"), c.enabled },
        });
    }
    return out;
}

void AppController::moveListColumn(int from, int to) {
    if (from < 0 || from >= m_listColumns.size() || to < 0 || to >= m_listColumns.size() || from == to)
        return;
    m_listColumns.move(from, to);
    saveSettings();
    emit listColumnsConfigChanged();
}

void AppController::setListColumnEnabled(int index, bool enabled) {
    if (index < 0 || index >= m_listColumns.size())
        return;
    if (m_listColumns[index].enabled == enabled)
        return;
    m_listColumns[index].enabled = enabled;
    if (m_listColumns[index].id == QLatin1String("type"))
        m_showFileTypeColumn = enabled;
    saveSettings();
    emit listColumnsConfigChanged();
    emit settingsChanged();
}

void AppController::setTreeViewEnabled(bool v) {
    if (m_treeViewEnabled == v)
        return;
    m_treeViewEnabled = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setSingleClickOpen(bool v) {
    if (m_singleClickOpen == v)
        return;
    m_singleClickOpen = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setGridScale(int v) {
    const int snapped = std::clamp(((v + 5) / 10) * 10, 70, 160);
    if (m_gridScale == snapped)
        return;
    m_gridScale = snapped;
    emit gridScaleChanged();
    m_deferredSaveTimer.start();
}

void AppController::setListScale(int v) {
    const int snapped = std::clamp(((v + 5) / 10) * 10, 70, 160);
    if (m_listScale == snapped)
        return;
    m_listScale = snapped;
    emit listScaleChanged();
    m_deferredSaveTimer.start();
}

void AppController::setShowMediaBadges(bool v) {
    if (m_showMediaBadges == v)
        return;
    m_showMediaBadges = v;
    saveSettings();
    emit settingsChanged();
}

void AppController::setShowThumbnails(bool v) {
    if (m_showThumbnails == v)
        return;
    m_showThumbnails = v;
    if (!v)
        ThumbnailProvider::trimCaches();
    saveSettings();
    emit settingsChanged();
}

QVariantMap AppController::shortcuts() const {
    QVariantMap out;
    for (const ShortcutDef& def : defaultShortcutDefs()) {
        const QString id = QLatin1String(def.id);
        out.insert(id, shortcutFor(id));
    }
    return out;
}

QVariantList AppController::shortcutDefinitions() const {
    QVariantList out;
    out.reserve(defaultShortcutDefs().size());
    for (const ShortcutDef& def : defaultShortcutDefs()) {
        const QString id = QLatin1String(def.id);
        const QString defSeq = QLatin1String(def.defaultSeq);
        const QString curSeq = m_shortcutOverrides.contains(id) ? m_shortcutOverrides.value(id) : defSeq;
        out.append(QVariantMap{
            { QStringLiteral("id"), id },
            { QStringLiteral("group"), QLatin1String(def.group) },
            { QStringLiteral("defaultSeq"), defSeq },
            { QStringLiteral("currentSeq"), curSeq },
            { QStringLiteral("isModified"), curSeq != defSeq },
        });
    }
    return out;
}

QString AppController::shortcutFor(const QString& actionId) const {
    if (m_shortcutOverrides.contains(actionId))
        return m_shortcutOverrides.value(actionId);
    for (const ShortcutDef& def : defaultShortcutDefs()) {
        if (actionId == QLatin1String(def.id))
            return QLatin1String(def.defaultSeq);
    }
    return {};
}

void AppController::setShortcut(const QString& actionId, const QString& sequence) {
    QString defSeq;
    bool known = false;
    for (const ShortcutDef& def : defaultShortcutDefs()) {
        if (actionId == QLatin1String(def.id)) {
            known = true;
            defSeq = QLatin1String(def.defaultSeq);
            break;
        }
    }
    if (!known)
        return;
    const QString clean = sequence.trimmed();
    if (clean == defSeq)
        m_shortcutOverrides.remove(actionId);
    else
        m_shortcutOverrides.insert(actionId, clean);
    saveSettings();
    emit shortcutsChanged();
    emit settingsChanged();
}

void AppController::resetShortcut(const QString& actionId) {
    if (!m_shortcutOverrides.remove(actionId))
        return;
    saveSettings();
    emit shortcutsChanged();
    emit settingsChanged();
}

void AppController::resetAllShortcuts() {
    if (m_shortcutOverrides.isEmpty())
        return;
    m_shortcutOverrides.clear();
    saveSettings();
    emit shortcutsChanged();
    emit settingsChanged();
}

QVariantMap AppController::systemInfo() const {
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty()) {
        if (struct passwd* pw = getpwuid(getuid())) {
            if (pw->pw_name && *pw->pw_name)
                user = QString::fromLocal8Bit(pw->pw_name);
        }
    }
    const QString host = QSysInfo::machineHostName();
    const QString userHost = (!user.isEmpty() && !host.isEmpty())
        ? QStringLiteral("%1@%2").arg(user, host)
        : (user.isEmpty() ? host : user);

    const QString product = QSysInfo::prettyProductName();
    const QString kernel = QSysInfo::kernelVersion();
    const QString osStr = !kernel.isEmpty() ? QStringLiteral("%1 (%2)").arg(product, kernel) : product;

    QString fsStr;
    const QStorageInfo storage(QDir::homePath());
    if (storage.isValid() && storage.isReady()) {
        const QString fsType = QString::fromLatin1(storage.fileSystemType()).trimmed();
        const QString avail = formatBytes(storage.bytesAvailable());
        const QString total = formatBytes(storage.bytesTotal());
        fsStr = fsType.isEmpty()
            ? QStringLiteral("%1 / %2").arg(avail, total)
            : QStringLiteral("%1 \u2022 %2 / %3").arg(fsType, avail, total);
    }

    QString sessionStr = qEnvironmentVariable("XDG_SESSION_TYPE").trimmed().toLower();
    if (sessionStr == QLatin1String("wayland"))
        sessionStr = QStringLiteral("Wayland");
    else if (sessionStr == QLatin1String("x11"))
        sessionStr = QStringLiteral("X11");
    else if (sessionStr.isEmpty())
        sessionStr = QGuiApplication::platformName();
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").trimmed();
    if (!desktop.isEmpty())
        sessionStr += QStringLiteral(" (") + desktop + QLatin1Char(')');

    return {
        { QStringLiteral("user"), user },
        { QStringLiteral("userHost"), userHost },
        { QStringLiteral("os"), osStr },
        { QStringLiteral("filesystem"), fsStr },
        { QStringLiteral("session"), sessionStr },
        { QStringLiteral("qtVersion"), QString::fromLatin1(qVersion()) },
    };
}

namespace {

bool isVirtualOrExistingPlace(const QString& id, const QString& path) {
    if (id == QLatin1String("trash") || id == QLatin1String("recent"))
        return !path.isEmpty();
    return !path.isEmpty() && QFileInfo(path).isDir();
}

} // namespace

QString AppController::resolveStandardPlacePath(const QString& id) {
    const QString home = QDir::cleanPath(QDir::homePath());
    if (id == QLatin1String("home"))
        return QFileInfo(home).isDir() ? home : QString();
    if (id == QLatin1String("desktop"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_DESKTOP_DIR"), QStandardPaths::DesktopLocation, true);
    if (id == QLatin1String("documents"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_DOCUMENTS_DIR"), QStandardPaths::DocumentsLocation, true);
    if (id == QLatin1String("downloads"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_DOWNLOAD_DIR"), QStandardPaths::DownloadLocation, true);
    if (id == QLatin1String("pictures"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_PICTURES_DIR"), QStandardPaths::PicturesLocation, true);
    if (id == QLatin1String("music"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_MUSIC_DIR"), QStandardPaths::MusicLocation, true);
    if (id == QLatin1String("videos"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_VIDEOS_DIR"), QStandardPaths::MoviesLocation, true);
    if (id == QLatin1String("public"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_PUBLICSHARE_DIR"), QStandardPaths::PublicShareLocation, true);
    if (id == QLatin1String("templates"))
        return resolveXdgOrStandardDir(QStringLiteral("XDG_TEMPLATES_DIR"), QStandardPaths::TemplatesLocation, true);
    if (id == QLatin1String("recent"))
        return QStringLiteral("recent:///");
    if (id == QLatin1String("trash"))
        return QStringLiteral("trash:///");
    return {};
}

QString AppController::iconForStandardPlace(const QString& id) {
    if (id == QLatin1String("home")) return QStringLiteral("home");
    if (id == QLatin1String("recent")) return QStringLiteral("history");
    if (id == QLatin1String("desktop")) return QStringLiteral("desktop_windows");
    if (id == QLatin1String("documents")) return QStringLiteral("description");
    if (id == QLatin1String("downloads")) return QStringLiteral("download");
    if (id == QLatin1String("pictures")) return QStringLiteral("image");
    if (id == QLatin1String("music")) return QStringLiteral("music_note");
    if (id == QLatin1String("videos")) return QStringLiteral("movie");
    if (id == QLatin1String("public")) return QStringLiteral("folder_shared");
    if (id == QLatin1String("templates")) return QStringLiteral("file_copy");
    if (id == QLatin1String("trash")) return QStringLiteral("delete");
    return QStringLiteral("folder");
}

QString AppController::labelForStandardPlace(const QString& id) {
    const auto* t = I18n::instance();
    if (id == QLatin1String("home")) return t->tr(QStringLiteral("place_home"));
    if (id == QLatin1String("recent")) return t->tr(QStringLiteral("place_recent"));
    if (id == QLatin1String("desktop")) return t->tr(QStringLiteral("place_desktop"));
    if (id == QLatin1String("documents")) return t->tr(QStringLiteral("place_documents"));
    if (id == QLatin1String("downloads")) return t->tr(QStringLiteral("place_downloads"));
    if (id == QLatin1String("pictures")) return t->tr(QStringLiteral("place_pictures"));
    if (id == QLatin1String("music")) return t->tr(QStringLiteral("place_music"));
    if (id == QLatin1String("videos")) return t->tr(QStringLiteral("place_videos"));
    if (id == QLatin1String("public")) return t->tr(QStringLiteral("place_public"));
    if (id == QLatin1String("templates")) return t->tr(QStringLiteral("place_templates"));
    if (id == QLatin1String("trash")) return t->tr(QStringLiteral("place_trash"));
    return id;
}

QVariantList AppController::sidebarPlacesConfig() const {
    QVariantList out;
    out.reserve(m_sidebarPlaces.size());
    for (const SidebarPlaceConfig& sp : m_sidebarPlaces) {
        const QString path = resolveStandardPlacePath(sp.id);
        if (!isVirtualOrExistingPlace(sp.id, path))
            continue;
        out.append(QVariantMap{
            { QStringLiteral("id"), sp.id },
            { QStringLiteral("label"), labelForStandardPlace(sp.id) },
            { QStringLiteral("icon"), iconForStandardPlace(sp.id) },
            { QStringLiteral("path"), path },
            { QStringLiteral("exists"), true },
            { QStringLiteral("enabled"), sp.enabled },
        });
    }
    return out;
}

QVariantList AppController::availableSidebarPlaces() const {
    QVariantList out;
    const QStringList& ids = allStandardPlaceIds();
    out.reserve(ids.size());
    for (const QString& id : ids) {
        const QString path = resolveStandardPlacePath(id);
        if (!isVirtualOrExistingPlace(id, path))
            continue;
        out.append(QVariantMap{
            { QStringLiteral("id"), id },
            { QStringLiteral("label"), labelForStandardPlace(id) },
            { QStringLiteral("icon"), iconForStandardPlace(id) },
            { QStringLiteral("path"), path },
            { QStringLiteral("exists"), true },
        });
    }
    return out;
}

namespace {

int mapVisiblePlaceIndex(const QList<AppController::SidebarPlaceConfig>& list, int visibleIdx) {
    if (visibleIdx < 0)
        return -1;
    int seen = 0;
    for (int i = 0; i < list.size(); ++i) {
        const QString path = AppController::resolveStandardPlacePath(list.at(i).id);
        if (!isVirtualOrExistingPlace(list.at(i).id, path))
            continue;
        if (seen == visibleIdx)
            return i;
        ++seen;
    }
    return -1;
}

} // namespace

void AppController::moveSidebarPlace(int from, int to) {
    const int realFrom = mapVisiblePlaceIndex(m_sidebarPlaces, from);
    const int realTo = mapVisiblePlaceIndex(m_sidebarPlaces, to);
    if (realFrom < 0 || realTo < 0 || realFrom == realTo)
        return;
    m_sidebarPlaces.move(realFrom, realTo);
    saveSettings();
    emit sidebarPlacesConfigChanged();
}

void AppController::moveSidebarPlaceById(const QString& fromId, const QString& toId) {
    if (fromId.isEmpty() || toId.isEmpty() || fromId == toId)
        return;
    int fromIdx = -1;
    int toIdx = -1;
    for (int i = 0; i < m_sidebarPlaces.size(); ++i) {
        if (m_sidebarPlaces.at(i).id == fromId)
            fromIdx = i;
        else if (m_sidebarPlaces.at(i).id == toId)
            toIdx = i;
    }
    if (fromIdx >= 0 && toIdx >= 0 && fromIdx != toIdx) {
        m_sidebarPlaces.move(fromIdx, toIdx);
        saveSettings();
        emit sidebarPlacesConfigChanged();
    }
}

void AppController::setSidebarPlaceEnabled(int index, bool enabled) {
    const int realIdx = mapVisiblePlaceIndex(m_sidebarPlaces, index);
    if (realIdx < 0)
        return;
    if (m_sidebarPlaces[realIdx].enabled == enabled)
        return;
    m_sidebarPlaces[realIdx].enabled = enabled;
    saveSettings();
    emit sidebarPlacesConfigChanged();
}

void AppController::removeSidebarPlace(int index) {
    const int realIdx = mapVisiblePlaceIndex(m_sidebarPlaces, index);
    if (realIdx < 0)
        return;
    m_sidebarPlaces.removeAt(realIdx);
    saveSettings();
    emit sidebarPlacesConfigChanged();
}

void AppController::addSidebarPlace(const QString& id) {
    if (!allStandardPlaceIds().contains(id))
        return;
    const QString path = resolveStandardPlacePath(id);
    if (!isVirtualOrExistingPlace(id, path))
        return;
    for (const SidebarPlaceConfig& sp : m_sidebarPlaces) {
        if (sp.id == id)
            return;
    }
    m_sidebarPlaces.append({ id, true });
    saveSettings();
    emit sidebarPlacesConfigChanged();
}

void AppController::setDriveSpaceMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("free")) ? QStringLiteral("free") : QStringLiteral("used");
    if (m_driveSpaceMode == norm)
        return;
    m_driveSpaceMode = norm;
    saveSettings();
    emit settingsChanged();
    emit sidebarDrivesConfigChanged();
}

void AppController::setDriveEnabled(const QString& driveId, bool enabled) {
    const QString clean = driveId.trimmed();
    if (clean.isEmpty())
        return;
    if (enabled) {
        if (!m_disabledDriveIds.removeAll(clean))
            return;
    } else {
        if (m_disabledDriveIds.contains(clean))
            return;
        m_disabledDriveIds.append(clean);
    }
    saveSettings();
    emit sidebarDrivesConfigChanged();
}

void AppController::removeSidebarDrive(const QString& driveId) {
    const QString clean = driveId.trimmed();
    if (clean.isEmpty())
        return;
    bool changed = false;
    if (m_disabledDriveIds.removeAll(clean) > 0)
        changed = true;
    if (m_revealedDriveIds.removeAll(clean) > 0) {
        changed = true;
    } else if (!m_removedDriveIds.contains(clean)) {
        m_removedDriveIds.append(clean);
        changed = true;
    }
    if (!changed)
        return;
    saveSettings();
    emit sidebarDrivesConfigChanged();
}

void AppController::addSidebarDrive(const QString& driveId, bool wasAutoHidden) {
    const QString clean = driveId.trimmed();
    if (clean.isEmpty())
        return;
    bool changed = false;
    if (m_removedDriveIds.removeAll(clean) > 0)
        changed = true;
    if (m_disabledDriveIds.removeAll(clean) > 0)
        changed = true;
    if (wasAutoHidden && !m_revealedDriveIds.contains(clean)) {
        m_revealedDriveIds.append(clean);
        changed = true;
    }
    if (!changed)
        return;
    saveSettings();
    emit sidebarDrivesConfigChanged();
}

void AppController::reorderSidebarDrives(const QStringList& visibleOrderedIds, int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= visibleOrderedIds.size() ||
        toIndex < 0 || toIndex >= visibleOrderedIds.size() || fromIndex == toIndex) {
        return;
    }
    QStringList reordered = visibleOrderedIds;
    reordered.move(fromIndex, toIndex);

    QSet<QString> seen;
    QStringList merged;
    merged.reserve(reordered.size() + m_driveOrder.size());
    for (const QString& id : reordered) {
        if (!id.isEmpty() && !seen.contains(id)) {
            seen.insert(id);
            merged.append(id);
        }
    }
    for (const QString& id : m_driveOrder) {
        if (!id.isEmpty() && !seen.contains(id)) {
            seen.insert(id);
            merged.append(id);
        }
    }
    if (m_driveOrder == merged)
        return;
    m_driveOrder = std::move(merged);
    saveSettings();
    emit sidebarDrivesConfigChanged();
}

QString AppController::mimeDefaultOverride(const QString& mimeType) const {
    return m_mimeDefaults.value(mimeType.trimmed());
}

void AppController::setMimeDefaultOverride(const QString& mimeType, const QString& handlerId) {
    const QString mt = mimeType.trimmed();
    if (mt.isEmpty())
        return;
    const QString val = handlerId.trimmed();
    if (val.isEmpty())
        m_mimeDefaults.remove(mt);
    else
        m_mimeDefaults.insert(mt, val);
    saveSettings();
    emit settingsChanged();
}

QStringList AppController::defaultHandledMimeTypes() {
    return {
        QStringLiteral("inode/directory"),
        QStringLiteral("application/zip"),
        QStringLiteral("application/x-zip-compressed"),
        QStringLiteral("application/x-7z-compressed"),
        QStringLiteral("application/vnd.rar"),
        QStringLiteral("application/x-rar"),
        QStringLiteral("application/x-rar-compressed"),
        QStringLiteral("application/x-tar"),
        QStringLiteral("application/gzip"),
        QStringLiteral("application/x-gzip"),
        QStringLiteral("application/x-compressed-tar"),
        QStringLiteral("application/zstd"),
        QStringLiteral("application/x-zstd-compressed-tar"),
        QStringLiteral("application/x-xz"),
        QStringLiteral("application/x-xz-compressed-tar"),
        QStringLiteral("application/x-bzip2"),
        QStringLiteral("application/x-bzip2-compressed-tar"),
        QStringLiteral("application/x-lz4"),
        QStringLiteral("application/x-lzma"),
        QStringLiteral("application/x-lzip"),
        QStringLiteral("application/x-cpio"),
        QStringLiteral("application/x-iso9660-image"),
        QStringLiteral("application/vnd.ms-cab-compressed"),
        QStringLiteral("application/x-archive"),
    };
}

QStringList AppController::defaultMediaViewerMimeTypes() {
    return {
        QStringLiteral("image/png"),
        QStringLiteral("image/jpeg"),
        QStringLiteral("image/webp"),
        QStringLiteral("image/gif"),
        QStringLiteral("image/bmp"),
        QStringLiteral("image/svg+xml"),
        QStringLiteral("image/avif"),
        QStringLiteral("image/heif"),
        QStringLiteral("image/heic"),
        QStringLiteral("image/tiff"),
        QStringLiteral("image/x-icon"),
        QStringLiteral("image/jxl"),
        QStringLiteral("video/mp4"),
        QStringLiteral("video/x-matroska"),
        QStringLiteral("video/webm"),
        QStringLiteral("video/quicktime"),
        QStringLiteral("video/x-msvideo"),
        QStringLiteral("video/mpeg"),
        QStringLiteral("video/ogg"),
        QStringLiteral("video/x-flv"),
        QStringLiteral("video/3gpp"),
        QStringLiteral("video/mp2t"),
        QStringLiteral("video/x-ms-wmv"),
        QStringLiteral("audio/mpeg"),
        QStringLiteral("audio/flac"),
        QStringLiteral("audio/ogg"),
        QStringLiteral("audio/wav"),
        QStringLiteral("audio/mp4"),
        QStringLiteral("audio/aac"),
        QStringLiteral("audio/opus"),
        QStringLiteral("audio/x-wav"),
    };
}

QString AppController::desktopFileContent() {
    QStringList desktopMimes = defaultHandledMimeTypes();
    for (const QString& mm : defaultMediaViewerMimeTypes()) {
        if (!desktopMimes.contains(mm))
            desktopMimes.append(mm);
    }
    if (!desktopMimes.contains(QStringLiteral("text/plain")))
        desktopMimes.append(QStringLiteral("text/plain"));
    for (const QString& pm : PluginManager::instance()->allPluginViewerMimeTypes()) {
        if (!pm.isEmpty() && !desktopMimes.contains(pm))
            desktopMimes.append(pm);
    }

    QString execCmd = QStringLiteral("nest");
    const QString homePrefix = QDir::cleanPath(QDir::homePath()) + QLatin1Char('/');
    const QString sysBin = QStandardPaths::findExecutable(QStringLiteral("nest"));
    if (sysBin.isEmpty() || sysBin.startsWith(homePrefix)) {
        const QString appBin = QCoreApplication::applicationFilePath();
        if (!appBin.isEmpty())
            execCmd = appBin;
    }

    return QStringLiteral(
        "[Desktop Entry]\n"
        "Name=nest\n"
        "GenericName=File Manager\n"
        "Comment=Fast, Material 3 Expressive file manager for Linux\n"
        "Exec=%1 %U\n"
        "Icon=dev.nest.FileManager\n"
        "Terminal=false\n"
        "Type=Application\n"
        "Categories=System;FileTools;FileManager;\n"
        "MimeType=%2;\n"
        "StartupNotify=true\n"
        "StartupWMClass=dev.nest.FileManager\n").arg(execCmd, desktopMimes.join(QLatin1Char(';')));
}

void AppController::refreshDefaultFileManagerStatus() {
    const QString desktopId = QStringLiteral("dev.nest.FileManager.desktop");
    const QStringList mimePaths = effectiveMimeAppsPathsInPriorityOrder(m_mimeAppsListOverride);
    QString dirDefault = lookupEffectiveMimeDefault(mimePaths, QStringLiteral("inode/directory"));
    QString zipDefault = lookupEffectiveMimeDefault(mimePaths, QStringLiteral("application/zip"));

    if (dirDefault.isEmpty() && m_mimeAppsListOverride.isEmpty() && !isPickerMode() &&
        m_startupMediaPath.isEmpty() && m_startupTextPath.isEmpty() && !m_startupAudioStandalone) {
        const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
        if (!xdgMime.isEmpty()) {
            QProcess proc;
            proc.start(xdgMime, { QStringLiteral("query"), QStringLiteral("default"), QStringLiteral("inode/directory") });
            if (proc.waitForFinished(500))
                dirDefault = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        }
    }

    bool desktopExecOk = true;
    bool dbusShadowedOk = true;
    if (m_mimeAppsListOverride.isEmpty()) {
        const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        const QString localDesktop = appsDir + QLatin1Char('/') + desktopId;
        if (QFileInfo::exists(localDesktop)) {
            QFile df(localDesktop);
            if (df.open(QIODevice::ReadOnly | QIODevice::Text)) {
                while (!df.atEnd()) {
                    const QString line = QString::fromUtf8(df.readLine()).trimmed();
                    if (line.startsWith(QLatin1String("Exec="))) {
                        QString cmd = line.mid(5).trimmed();
                        const int sp = cmd.indexOf(QLatin1Char(' '));
                        if (sp > 0)
                            cmd = cmd.left(sp);
                        if (cmd.startsWith(QLatin1Char('"')) && cmd.endsWith(QLatin1Char('"')) && cmd.size() >= 2)
                            cmd = cmd.mid(1, cmd.size() - 2);
                        const QString appBin = QFileInfo(QCoreApplication::applicationFilePath()).fileName();
                        desktopExecOk = QFileInfo(cmd).isAbsolute()
                            ? QFileInfo::exists(cmd)
                            : (!QStandardPaths::findExecutable(cmd).isEmpty() || cmd == appBin);
                        break;
                    }
                }
            }
        }
        dbusShadowedOk = areCompetingFileManager1ServicesShadowed();
    }

    const bool next = (dirDefault == desktopId) && (zipDefault == desktopId) && desktopExecOk && dbusShadowedOk;
    if (m_isDefaultFileManager != next) {
        m_isDefaultFileManager = next;
        emit defaultFileManagerChanged();
    }
}

void AppController::refreshDefaultMediaViewerStatus() {
    const QString desktopId = QStringLiteral("dev.nest.FileManager.desktop");
    const QStringList mimePaths = effectiveMimeAppsPathsInPriorityOrder(m_mimeAppsListOverride);
    QString imgDefault = lookupEffectiveMimeDefault(mimePaths, QStringLiteral("image/png"));
    QString vidDefault = lookupEffectiveMimeDefault(mimePaths, QStringLiteral("video/mp4"));

    if ((imgDefault.isEmpty() || vidDefault.isEmpty()) && m_mimeAppsListOverride.isEmpty() && !isPickerMode() &&
        m_startupMediaPath.isEmpty() && m_startupTextPath.isEmpty() && !m_startupAudioStandalone) {
        const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
        if (!xdgMime.isEmpty()) {
            auto queryMime = [&](const QString& mt) {
                QProcess proc;
                proc.start(xdgMime, { QStringLiteral("query"), QStringLiteral("default"), mt });
                return proc.waitForFinished(400) ? QString::fromUtf8(proc.readAllStandardOutput()).trimmed() : QString();
            };
            if (imgDefault.isEmpty())
                imgDefault = queryMime(QStringLiteral("image/png"));
            if (vidDefault.isEmpty())
                vidDefault = queryMime(QStringLiteral("video/mp4"));
        }
    }

    const bool next = (imgDefault == desktopId) && (vidDefault == desktopId);
    if (m_isDefaultMediaViewer != next) {
        m_isDefaultMediaViewer = next;
        emit defaultMediaViewerChanged();
    }
}

void AppController::syncDesktopMimeAssociations() {
    if (!m_mimeAppsListOverride.isEmpty())
        return;
    const QStringList pluginMimes = PluginManager::instance()->allPluginViewerMimeTypes();
    const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    if (appsDir.isEmpty())
        return;
    const QString desktopPath = appsDir + QStringLiteral("/dev.nest.FileManager.desktop");
    if (pluginMimes.isEmpty() && !QFileInfo::exists(desktopPath))
        return;

    const QString nextContent = desktopFileContent();
    if (QFileInfo::exists(desktopPath)) {
        QFile existing(desktopPath);
        if (existing.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (QString::fromUtf8(existing.readAll()) == nextContent)
                return;
        }
    }
    QDir().mkpath(appsDir);
    QSaveFile df(desktopPath);
    if (df.open(QIODevice::WriteOnly | QIODevice::Text)) {
        df.write(nextContent.toUtf8());
        if (df.commit()) {
            const QString updateDb = QStandardPaths::findExecutable(QStringLiteral("update-desktop-database"));
            if (!updateDb.isEmpty())
                QProcess::startDetached(updateDb, { appsDir });
        }
    }
}

bool AppController::openUrlExternal(const QString& url) const {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        return false;
    return QDesktopServices::openUrl(QUrl::fromUserInput(trimmed));
}

bool AppController::applyMimeDefaultsToList(const QStringList& mimes, const QString& desktopId) {
    QSet<QString> managedSet;
    for (const QString& m : mimes)
        managedSet.insert(m);

    auto writeDefaultsToFile = [&](const QString& targetPath) -> bool {
        QDir().mkpath(QFileInfo(targetPath).absolutePath());
        QStringList lines;
        {
            QFile existing(targetPath);
            if (existing.open(QIODevice::ReadOnly | QIODevice::Text)) {
                while (!existing.atEnd())
                    lines.append(QString::fromUtf8(existing.readLine()).remove(QLatin1Char('\r')).remove(QLatin1Char('\n')));
            }
        }

        QStringList outLines;
        bool foundDefaultSection = false;
        bool inDefaultSection = false;
        bool insertedManaged = false;

        auto appendManaged = [&]() {
            if (insertedManaged)
                return;
            insertedManaged = true;
            for (const QString& m : mimes)
                outLines.append(m + QLatin1Char('=') + desktopId);
        };

        for (const QString& line : std::as_const(lines)) {
            const QString trimmed = line.trimmed();
            if (trimmed.startsWith(QLatin1Char('['))) {
                if (inDefaultSection)
                    appendManaged();
                inDefaultSection = (trimmed == QLatin1String("[Default Applications]"));
                if (inDefaultSection)
                    foundDefaultSection = true;
                outLines.append(line);
                continue;
            }
            if (inDefaultSection) {
                const int eq = trimmed.indexOf(QLatin1Char('='));
                if (eq > 0 && managedSet.contains(trimmed.left(eq).trimmed()))
                    continue;
            }
            outLines.append(line);
        }
        if (inDefaultSection)
            appendManaged();

        if (!foundDefaultSection) {
            if (!outLines.isEmpty() && !outLines.last().trimmed().isEmpty())
                outLines.append(QString());
            outLines.append(QStringLiteral("[Default Applications]"));
            appendManaged();
        }

        QSaveFile save(targetPath);
        if (!save.open(QIODevice::WriteOnly | QIODevice::Text))
            return false;
        save.write((outLines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
        return save.commit();
    };

    const QStringList targets = allUserMimeAppsTargets(m_mimeAppsListOverride);
    bool primaryOk = false;
    for (int i = 0; i < targets.size(); ++i) {
        const bool ok = writeDefaultsToFile(targets.at(i));
        if (i == 0)
            primaryOk = ok;
    }
    if (!primaryOk)
        return false;

    if (m_mimeAppsListOverride.isEmpty()) {
        const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
        if (!xdgMime.isEmpty()) {
            QStringList args{ QStringLiteral("default"), desktopId };
            args.append(mimes);
            QProcess::execute(xdgMime, args);
        }
        const QString gio = QStandardPaths::findExecutable(QStringLiteral("gio"));
        if (!gio.isEmpty() && mimes.contains(QStringLiteral("inode/directory")))
            QProcess::execute(gio, { QStringLiteral("mime"), QStringLiteral("inode/directory"), desktopId });
        const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        const QString updateDb = QStandardPaths::findExecutable(QStringLiteral("update-desktop-database"));
        if (!updateDb.isEmpty() && !appsDir.isEmpty())
            QProcess::startDetached(updateDb, { appsDir });
    }
    updateMimeWatchers();
    return true;
}

bool AppController::setAsDefaultFileManager() {
    const QString desktopId = QStringLiteral("dev.nest.FileManager.desktop");
    const QStringList mimes = defaultHandledMimeTypes();

    if (m_mimeAppsListOverride.isEmpty()) {
        const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        if (!appsDir.isEmpty()) {
            QDir().mkpath(appsDir);
            QSaveFile df(appsDir + QLatin1Char('/') + desktopId);
            if (df.open(QIODevice::WriteOnly | QIODevice::Text)) {
                df.write(desktopFileContent().toUtf8());
                df.commit();
            }
        }

        const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        const QString binPath = QCoreApplication::applicationFilePath();
        if (!dataHome.isEmpty() && !binPath.isEmpty()) {
            const QString dbusServicesDir = dataHome + QStringLiteral("/dbus-1/services");
            QDir().mkpath(dbusServicesDir);

            // Shadow all competing org.freedesktop.FileManager1 service files (e.g. Dolphin, Thunar, Nautilus)
            // without SystemdService= so dbus-broker routes FileManager1 calls to nest.
            const QString fm1Body = QStringLiteral(
                "[D-BUS Service]\n"
                "Name=org.freedesktop.FileManager1\n"
                "Exec=%1 --filemanager1\n").arg(binPath);
            for (const QString& svcFile : competingFileManager1ServiceNames()) {
                QSaveFile fm1(dbusServicesDir + QLatin1Char('/') + svcFile);
                if (fm1.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    fm1.write(fm1Body.toUtf8());
                    fm1.commit();
                }
            }

            {
                QSaveFile portalSvc(dbusServicesDir + QStringLiteral("/org.freedesktop.impl.portal.desktop.nest.service"));
                if (portalSvc.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    const QString body = QStringLiteral(
                        "[D-BUS Service]\n"
                        "Name=org.freedesktop.impl.portal.desktop.nest\n"
                        "Exec=%1 --portal\n").arg(binPath);
                    portalSvc.write(body.toUtf8());
                    portalSvc.commit();
                }
            }

            const QString portalsDir = dataHome + QStringLiteral("/xdg-desktop-portal/portals");
            QDir().mkpath(portalsDir);
            {
                QSaveFile pf(portalsDir + QStringLiteral("/nest.portal"));
                if (pf.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    pf.write(QByteArrayLiteral(
                        "[portal]\n"
                        "DBusName=org.freedesktop.impl.portal.desktop.nest\n"
                        "Interfaces=org.freedesktop.impl.portal.FileChooser;\n"
                        "UseIn=hyprland;wlroots;sway;niri;kde;gnome;xfce;lxqt;\n"));
                    pf.commit();
                }
            }
        }

        const QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
        if (!cfgHome.isEmpty()) {
            const QString portalCfgDir = cfgHome + QStringLiteral("/xdg-desktop-portal");
            QDir().mkpath(portalCfgDir);
            const QString userPortalsConf = portalCfgDir + QStringLiteral("/portals.conf");

            QStringList confLines;
            auto readLinesFromFile = [](const QString& path, QStringList* out) -> bool {
                QFile pf(path);
                if (!pf.open(QIODevice::ReadOnly | QIODevice::Text))
                    return false;
                while (!pf.atEnd())
                    out->append(QString::fromUtf8(pf.readLine()).remove(QLatin1Char('\r')).remove(QLatin1Char('\n')));
                return true;
            };

            if (!readLinesFromFile(userPortalsConf, &confLines)) {
                const QString deEnv = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
                const QStringList des = deEnv.split(QLatin1Char(':'), Qt::SkipEmptyParts);
                bool seeded = false;
                for (const QString& de : des) {
                    const QString candidate = QStringLiteral("/usr/share/xdg-desktop-portal/%1-portals.conf").arg(de.trimmed().toLower());
                    if (readLinesFromFile(candidate, &confLines)) {
                        seeded = true;
                        break;
                    }
                }
                if (!seeded)
                    readLinesFromFile(QStringLiteral("/usr/share/xdg-desktop-portal/portals.conf"), &confLines);
            }

            auto updatePortalConfFile = [](const QString& path, QStringList rawLines) {
                const QString fcKey = QStringLiteral("org.freedesktop.impl.portal.FileChooser");
                QStringList updated;
                bool hasPreferred = false;
                bool inPreferred = false;
                bool wroteFc = false;

                auto mergedFileChooserValue = [](const QString& existingVal) {
                    QStringList backends{ QStringLiteral("nest") };
                    for (const QString& part : existingVal.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                        const QString trimmed = part.trimmed();
                        if (!trimmed.isEmpty() && trimmed != QLatin1String("nest") && !backends.contains(trimmed))
                            backends.append(trimmed);
                    }
                    if (backends.size() == 1)
                        backends.append(QStringLiteral("gtk"));
                    return backends.join(QLatin1Char(';'));
                };

                for (const QString& line : std::as_const(rawLines)) {
                    const QString trimmed = line.trimmed();
                    if (trimmed.startsWith(QLatin1Char('['))) {
                        if (inPreferred && !wroteFc) {
                            updated.append(fcKey + QStringLiteral("=nest;gtk"));
                            wroteFc = true;
                        }
                        inPreferred = (trimmed == QLatin1String("[preferred]"));
                        if (inPreferred)
                            hasPreferred = true;
                        updated.append(line);
                        continue;
                    }
                    if (inPreferred) {
                        const int eq = trimmed.indexOf(QLatin1Char('='));
                        if (eq > 0 && trimmed.left(eq).trimmed() == fcKey) {
                            updated.append(fcKey + QLatin1Char('=') + mergedFileChooserValue(trimmed.mid(eq + 1)));
                            wroteFc = true;
                            continue;
                        }
                    }
                    updated.append(line);
                }
                if (inPreferred && !wroteFc) {
                    updated.append(fcKey + QStringLiteral("=nest;gtk"));
                    wroteFc = true;
                }
                if (!hasPreferred) {
                    if (!updated.isEmpty() && !updated.last().trimmed().isEmpty())
                        updated.append(QString());
                    updated.append(QStringLiteral("[preferred]"));
                    updated.append(fcKey + QStringLiteral("=nest;gtk"));
                }

                QSaveFile out(path);
                if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
                    out.write((updated.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
                    out.commit();
                }
            };

            updatePortalConfFile(userPortalsConf, confLines);
            const QStringList deSpecific = QDir(portalCfgDir).entryList({ QStringLiteral("*-portals.conf") }, QDir::Files);
            for (const QString& fname : deSpecific) {
                QStringList deLines;
                const QString dePath = portalCfgDir + QLatin1Char('/') + fname;
                if (readLinesFromFile(dePath, &deLines))
                    updatePortalConfFile(dePath, deLines);
            }
        }
    }

    if (!applyMimeDefaultsToList(mimes, desktopId)) {
        emit errorMessage(I18n::instance()->tr(QStringLiteral("toast_default_fm_err")));
        return false;
    }

    if (m_mimeAppsListOverride.isEmpty()) {
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("ReloadConfig")));
        const QString systemctl = QStandardPaths::findExecutable(QStringLiteral("systemctl"));
        if (!systemctl.isEmpty())
            QProcess::startDetached(systemctl, { QStringLiteral("--user"), QStringLiteral("try-restart"), QStringLiteral("xdg-desktop-portal.service") });
    }

    refreshDefaultFileManagerStatus();
    emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_default_fm_done")));
    return true;
}

bool AppController::setAsDefaultMediaViewer() {
    const QString desktopId = QStringLiteral("dev.nest.FileManager.desktop");
    if (m_mimeAppsListOverride.isEmpty()) {
        const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        if (!appsDir.isEmpty()) {
            QDir().mkpath(appsDir);
            QSaveFile df(appsDir + QLatin1Char('/') + desktopId);
            if (df.open(QIODevice::WriteOnly | QIODevice::Text)) {
                df.write(desktopFileContent().toUtf8());
                df.commit();
            }
        }
    }

    if (!applyMimeDefaultsToList(defaultMediaViewerMimeTypes(), desktopId)) {
        emit errorMessage(I18n::instance()->tr(QStringLiteral("toast_default_fm_err")));
        return false;
    }

    // Clear external overrides for photo, video & audio types so nest's built-in viewer handles them directly
    bool clearedOverrides = false;
    for (auto it = m_mimeDefaults.begin(); it != m_mimeDefaults.end();) {
        if ((it.key().startsWith(QLatin1String("image/")) || it.key().startsWith(QLatin1String("video/")) ||
             it.key().startsWith(QLatin1String("audio/"))) &&
            it.value() != QLatin1String("__nest_builtin__")) {
            it = m_mimeDefaults.erase(it);
            clearedOverrides = true;
        } else {
            ++it;
        }
    }
    if (clearedOverrides) {
        saveSettings();
        emit settingsChanged();
    }

    refreshDefaultMediaViewerStatus();
    emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_default_media_done")));
    return true;
}

namespace {

bool copyDirectoryRecursively(const QString& srcDir, const QString& dstDir) {
    QDir src(srcDir);
    if (!src.exists())
        return false;
    QDir().mkpath(dstDir);
    const QFileInfoList entries = src.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo& info : entries) {
        const QString target = dstDir + QLatin1Char('/') + info.fileName();
        if (info.isSymLink()) {
            QByteArray linkBuf(4096, '\0');
            const QByteArray nativeSrc = QFile::encodeName(info.absoluteFilePath());
            const ssize_t len = ::readlink(nativeSrc.constData(), linkBuf.data(), static_cast<size_t>(linkBuf.size() - 1));
            if (len > 0) {
                linkBuf.truncate(static_cast<int>(len));
                QFile::remove(target);
                const QByteArray nativeDst = QFile::encodeName(target);
                if (::symlink(linkBuf.constData(), nativeDst.constData()) == 0)
                    continue;
            }
        }
        if (info.isDir()) {
            if (!copyDirectoryRecursively(info.absoluteFilePath(), target))
                return false;
        } else {
            QFile::remove(target);
            if (!QFile::copy(info.absoluteFilePath(), target))
                return false;
        }
    }
    return true;
}

QString findBundledNestIconTheme() {
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");

    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir::cleanPath(appDir + QStringLiteral("/../share/icons/Nest")),
        QDir::cleanPath(appDir + QStringLiteral("/../data/icon-theme/Nest")),
        QDir::cleanPath(appDir + QStringLiteral("/../../data/icon-theme/Nest")),
        QStringLiteral("/usr/local/share/icons/Nest"),
        QStringLiteral("/usr/share/icons/Nest"),
        dataHome + QStringLiteral("/icons/Nest"),
    };
    for (const QString& dir : candidates) {
        if (QFileInfo::exists(dir + QStringLiteral("/index.theme")))
            return dir;
    }
    return {};
}

bool setIniSectionKey(const QString& filePath, const QString& section, const QString& key, const QString& value) {
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    QStringList lines;
    {
        QFile f(filePath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            while (!f.atEnd())
                lines.append(QString::fromUtf8(f.readLine()).remove(QLatin1Char('\r')).remove(QLatin1Char('\n')));
        }
    }

    const QString secHeader = QLatin1Char('[') + section + QLatin1Char(']');
    QStringList out;
    bool inSection = false;
    bool seenSection = false;
    bool wroteKey = false;

    for (const QString& line : std::as_const(lines)) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            if (inSection && !wroteKey)
                out.append(key + QLatin1Char('=') + value);
            inSection = (trimmed == secHeader);
            if (inSection)
                seenSection = true;
            out.append(line);
            continue;
        }
        if (inSection && (trimmed.startsWith(key + QLatin1Char('=')) || trimmed.startsWith(key + QLatin1Char(' ')))) {
            if (!wroteKey) {
                out.append(key + QLatin1Char('=') + value);
                wroteKey = true;
            }
            continue;
        }
        out.append(line);
    }

    if (inSection && !wroteKey)
        out.append(key + QLatin1Char('=') + value);
    if (!seenSection) {
        if (!out.isEmpty() && !out.last().isEmpty())
            out.append(QString());
        out.append(secHeader);
        out.append(key + QLatin1Char('=') + value);
    }

    QSaveFile sf(filePath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    sf.write((out.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    return sf.commit();
}

} // namespace

void AppController::setIconThemeScope(const QString& scope) {
    applyNestIconThemeScope(scope);
}

void AppController::refreshIconThemeStatus() {
    if (m_iconThemeScope == QLatin1String("system")) {
        const QString sys = IconProvider::detectSystemIconTheme();
        const bool sysIsNest = (sys.compare(QStringLiteral("Nest"), Qt::CaseInsensitive) == 0);
        if (!sysIsNest) {
            m_iconThemeScope = QStringLiteral("none");
            IconProvider::setForceNestTheme(false);
            m_isNestIconThemeActive = false;
            saveSettings();
            IconProvider::reloadAll();
            ++m_iconThemeRevision;
            emit iconThemeChanged();
            return;
        }
        IconProvider::setForceNestTheme(true);
        if (!m_isNestIconThemeActive) {
            m_isNestIconThemeActive = true;
            IconProvider::reloadAll();
            ++m_iconThemeRevision;
            emit iconThemeChanged();
        }
        return;
    }

    if (m_iconThemeScope == QLatin1String("nest")) {
        IconProvider::setForceNestTheme(true);
        if (!m_isNestIconThemeActive) {
            m_isNestIconThemeActive = true;
            IconProvider::reloadAll();
            ++m_iconThemeRevision;
            emit iconThemeChanged();
        }
        return;
    }

    IconProvider::setForceNestTheme(false);
    const bool next = IconProvider::isNestIconThemeActive();
    if (m_isNestIconThemeActive != next) {
        m_isNestIconThemeActive = next;
        IconProvider::reloadAll();
        ++m_iconThemeRevision;
        emit iconThemeChanged();
    }
}

namespace {

bool updateJsonNestedKey(const QString& filePath,
                         const QString& sectionKey,
                         const QString& key,
                         const QString& value,
                         bool removeIfMatchesNest) {
    QJsonObject root;
    const QFileInfo fi(filePath);
    if (fi.exists()) {
        QFile f(filePath);
        if (!f.open(QIODevice::ReadOnly))
            return false;
        const QByteArray raw = f.readAll().trimmed();
        if (!raw.isEmpty()) {
            QJsonParseError err;
            const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
            if (err.error != QJsonParseError::NoError || !doc.isObject())
                return false;
            root = doc.object();
        }
    } else if (removeIfMatchesNest) {
        return true;
    } else {
        QDir().mkpath(fi.absolutePath());
    }

    QJsonObject section = root.value(sectionKey).toObject();
    if (removeIfMatchesNest) {
        if (!section.contains(key))
            return true;
        if (section.value(key).toString().compare(QStringLiteral("Nest"), Qt::CaseInsensitive) != 0)
            return true;
        section.remove(key);
        if (section.isEmpty())
            root.remove(sectionKey);
        else
            root.insert(sectionKey, section);
    } else {
        section.insert(key, value);
        root.insert(sectionKey, section);
    }

    QSaveFile sf(filePath);
    if (!sf.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    sf.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return sf.commit();
}

bool applySystemIconThemeTargets(const QString& themeName, QFileSystemWatcher* watcher) {
    QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");

    const QStringList gtkFiles = {
        cfgHome + QStringLiteral("/gtk-3.0/settings.ini"),
        cfgHome + QStringLiteral("/gtk-4.0/settings.ini"),
    };
    for (const QString& ini : gtkFiles) {
        setIniSectionKey(ini, QStringLiteral("Settings"), QStringLiteral("gtk-icon-theme-name"), themeName);
        if (watcher && QFileInfo::exists(ini) && !watcher->files().contains(ini))
            watcher->addPath(ini);
    }

    const QString gsettings = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (!gsettings.isEmpty()) {
        QProcess::execute(gsettings, { QStringLiteral("set"), QStringLiteral("org.gnome.desktop.interface"),
                                       QStringLiteral("icon-theme"), themeName });
        const QStringList otherSchemas = {
            QStringLiteral("org.cinnamon.desktop.interface"),
            QStringLiteral("org.mate.interface"),
        };
        for (const QString& schema : otherSchemas) {
            QProcess probe;
            probe.start(gsettings, { QStringLiteral("writable"), schema, QStringLiteral("icon-theme") });
            if (probe.waitForFinished(250) && probe.exitCode() == 0) {
                QProcess::execute(gsettings, { QStringLiteral("set"), schema,
                                               QStringLiteral("icon-theme"), themeName });
            }
        }
    }

    const QString xfconf = QStandardPaths::findExecutable(QStringLiteral("xfconf-query"));
    if (!xfconf.isEmpty()) {
        QProcess::execute(xfconf, { QStringLiteral("-c"), QStringLiteral("xsettings"),
                                    QStringLiteral("-p"), QStringLiteral("/Net/IconThemeName"),
                                    QStringLiteral("-s"), themeName });
    }

    const QString kdeGlobals = cfgHome + QStringLiteral("/kdeglobals");
    const QString kwrite6 = QStandardPaths::findExecutable(QStringLiteral("kwriteconfig6"));
    const QString kwrite5 = QStandardPaths::findExecutable(QStringLiteral("kwriteconfig5"));
    const QString kwrite = !kwrite6.isEmpty() ? kwrite6 : kwrite5;
    if (!kwrite.isEmpty()) {
        QProcess::execute(kwrite, { QStringLiteral("--file"), kdeGlobals,
                                    QStringLiteral("--group"), QStringLiteral("Icons"),
                                    QStringLiteral("--key"), QStringLiteral("Theme"),
                                    themeName });
    } else {
        setIniSectionKey(kdeGlobals, QStringLiteral("Icons"), QStringLiteral("Theme"), themeName);
    }
    if (watcher && QFileInfo::exists(kdeGlobals) && !watcher->files().contains(kdeGlobals))
        watcher->addPath(kdeGlobals);

    {
        QDBusMessage msg = QDBusMessage::createSignal(
            QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"));
        msg << 0;
        QDBusConnection::sessionBus().send(msg);
    }

    const QString qt6ct = cfgHome + QStringLiteral("/qt6ct/qt6ct.conf");
    if (QFileInfo::exists(qt6ct))
        setIniSectionKey(qt6ct, QStringLiteral("Appearance"), QStringLiteral("icon_theme"), themeName);

    const QString qt5ct = cfgHome + QStringLiteral("/qt5ct/qt5ct.conf");
    if (QFileInfo::exists(qt5ct))
        setIniSectionKey(qt5ct, QStringLiteral("Appearance"), QStringLiteral("icon_theme"), themeName);

    const QString lxqt = cfgHome + QStringLiteral("/lxqt/lxqt.conf");
    if (QFileInfo::exists(lxqt))
        setIniSectionKey(lxqt, QStringLiteral("General"), QStringLiteral("icon_theme"), themeName);

    const QString qtengine = cfgHome + QStringLiteral("/qtengine/config.json");
    if (QFileInfo::exists(qtengine)) {
        updateJsonNestedKey(qtengine, QStringLiteral("theme"), QStringLiteral("iconTheme"), themeName, false);
        if (watcher && !watcher->files().contains(qtengine))
            watcher->addPath(qtengine);
    }

    const QString caelestiaDir = cfgHome + QStringLiteral("/caelestia");
    if (QDir(caelestiaDir).exists()) {
        const QString cliJson = caelestiaDir + QStringLiteral("/cli.json");
        const bool applyingNest = (themeName.compare(QLatin1String("Nest"), Qt::CaseInsensitive) == 0);
        if (applyingNest) {
            updateJsonNestedKey(cliJson, QStringLiteral("theme"), QStringLiteral("iconTheme"),
                                QStringLiteral("Nest"), false);
        } else if (QFileInfo::exists(cliJson)) {
            updateJsonNestedKey(cliJson, QStringLiteral("theme"), QStringLiteral("iconTheme"),
                                QString(), true);
        }
    }
    return true;
}

QString detectFallbackNonNestIconTheme() {
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    const QStringList bases = {
        QDir::homePath() + QStringLiteral("/.icons"),
        dataHome + QStringLiteral("/icons"),
        QStringLiteral("/usr/local/share/icons"),
        QStringLiteral("/usr/share/icons"),
    };
    const QStringList candidates = {
        QStringLiteral("Papirus-Dark"),
        QStringLiteral("Papirus"),
        QStringLiteral("breeze-dark"),
        QStringLiteral("breeze"),
        QStringLiteral("Adwaita"),
        QStringLiteral("hicolor"),
    };
    for (const QString& theme : candidates) {
        for (const QString& base : bases) {
            if (QFileInfo::exists(base + QLatin1Char('/') + theme + QStringLiteral("/index.theme")))
                return theme;
        }
    }
    return QStringLiteral("hicolor");
}

} // namespace

bool AppController::applyNestIconTheme() {
    return applyNestIconThemeScope(QStringLiteral("system"));
}

bool AppController::applyNestIconThemeScope(const QString& rawScope) {
    const QString scope = (rawScope == QLatin1String("nest") || rawScope == QLatin1String("system"))
        ? rawScope : QStringLiteral("none");
    const bool silentReapply = (scope == QLatin1String("system") && m_iconThemeScope == QLatin1String("system")
        && (QDateTime::currentMSecsSinceEpoch() - m_lastIconReapplyMs <= 3000));

    if (scope == QLatin1String("none")) {
        const bool wasSystem = (m_iconThemeScope == QLatin1String("system"))
            || (IconProvider::detectSystemIconTheme().compare(QStringLiteral("Nest"), Qt::CaseInsensitive) == 0);
        m_iconThemeScope = QStringLiteral("none");
        IconProvider::setForceNestTheme(false);
        if (wasSystem)
            applySystemIconThemeTargets(detectFallbackNonNestIconTheme(), m_iconConfigWatcher);
        saveSettings();
        IconProvider::reloadAll();
        m_isNestIconThemeActive = IconProvider::isNestIconThemeActive();
        ++m_iconThemeRevision;
        emit iconThemeChanged();
        emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_icons_reset")));
        return true;
    }

    const QString srcTheme = findBundledNestIconTheme();
    if (srcTheme.isEmpty())
        return false;

    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    const QString destTheme = dataHome + QStringLiteral("/icons/Nest");

    if (QDir::cleanPath(srcTheme) != QDir::cleanPath(destTheme)) {
        if (!copyDirectoryRecursively(srcTheme, destTheme))
            return false;
    }

    if (scope == QLatin1String("system")) {
        m_lastIconReapplyMs = QDateTime::currentMSecsSinceEpoch();
        const QString gtkCache = QStandardPaths::findExecutable(QStringLiteral("gtk-update-icon-cache"));
        if (!gtkCache.isEmpty())
            QProcess::execute(gtkCache, { QStringLiteral("-f"), QStringLiteral("-t"), destTheme });
        applySystemIconThemeTargets(QStringLiteral("Nest"), m_iconConfigWatcher);
    } else if (scope == QLatin1String("nest")) {
        const bool wasSystem = (m_iconThemeScope == QLatin1String("system"))
            || (IconProvider::detectSystemIconTheme().compare(QStringLiteral("Nest"), Qt::CaseInsensitive) == 0);
        if (wasSystem)
            applySystemIconThemeTargets(detectFallbackNonNestIconTheme(), m_iconConfigWatcher);
    }

    m_iconThemeScope = scope;
    IconProvider::setForceNestTheme(true);
    saveSettings();
    IconProvider::reloadAll();
    m_isNestIconThemeActive = true;
    ++m_iconThemeRevision;
    emit iconThemeChanged();
    if (!silentReapply) {
        emit toastMessage(I18n::instance()->tr(scope == QLatin1String("nest")
            ? QStringLiteral("toast_icons_applied_nest")
            : QStringLiteral("toast_icons_applied")));
    }
    return true;
}

QVariantMap AppController::readAudioMeta(const QString& path) const {
    const QFileInfo fi(path);
    QString title = fi.completeBaseName();
    if (title.isEmpty())
        title = fi.fileName();
    QString artist;
    QString album;
#ifdef NEST_HAS_TAGLIB
    if (fi.exists()) {
        const QByteArray native = QFile::encodeName(path);
        TagLib::FileRef ref(native.constData());
        if (!ref.isNull() && ref.tag()) {
            const auto* tag = ref.tag();
            const QString t = QString::fromUtf8(tag->title().toCString(true)).trimmed();
            const QString a = QString::fromUtf8(tag->artist().toCString(true)).trimmed();
            const QString al = QString::fromUtf8(tag->album().toCString(true)).trimmed();
            if (!t.isEmpty())
                title = t;
            if (!a.isEmpty())
                artist = a;
            if (!al.isEmpty())
                album = al;
        }
    }
#endif
    return {
        { QStringLiteral("title"), title },
        { QStringLiteral("artist"), artist },
        { QStringLiteral("album"), album },
    };
}

bool AppController::nativeTilingWm() const {
    return WmHelper::isTilingWm();
}

void AppController::setStartupMedia(const QString& path, int posMs, bool muted) {
    m_startupMediaPath = path;
    m_startupMediaPosMs = std::max(0, posMs);
    m_startupMediaMuted = muted;
}

bool AppController::isVisualMediaFile(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists() || fi.isDir())
        return false;
    static const QSet<QString> kExts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp"),
        QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("svg"), QStringLiteral("avif"),
        QStringLiteral("heic"), QStringLiteral("tiff"), QStringLiteral("tif"), QStringLiteral("jxl"),
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("mov"),
        QStringLiteral("avi"), QStringLiteral("m4v"), QStringLiteral("wmv"), QStringLiteral("flv"),
    };
    if (kExts.contains(fi.suffix().toLower()))
        return true;
    QMimeDatabase db;
    const QString mime = db.mimeTypeForFile(fi, QMimeDatabase::MatchDefault).name();
    return mime.startsWith(QLatin1String("image/")) || mime.startsWith(QLatin1String("video/"));
}

bool AppController::isAudioMediaFile(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists() || fi.isDir())
        return false;
    static const QSet<QString> kExts = {
        QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"),
        QStringLiteral("opus"), QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac"),
        QStringLiteral("alac"), QStringLiteral("wma"), QStringLiteral("aiff"),
    };
    if (kExts.contains(fi.suffix().toLower()))
        return true;
    QMimeDatabase db;
    const QString mime = db.mimeTypeForFile(fi, QMimeDatabase::MatchDefault).name();
    return mime.startsWith(QLatin1String("audio/"));
}

bool AppController::isAutoInAppTextFile(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists() || fi.isDir())
        return false;
    const QString ext = fi.suffix().toLower();
    return ext == QLatin1String("txt");
}

bool AppController::isTextFile(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists() || fi.isDir())
        return false;
    if (isVisualMediaFile(path) || isAudioMediaFile(path))
        return false;

    const QString ext = fi.suffix().toLower();
    static const QSet<QString> kTextExts = {
        QStringLiteral("txt"), QStringLiteral("log"),
        QStringLiteral("json"), QStringLiteral("jsonc"), QStringLiteral("yaml"), QStringLiteral("yml"),
        QStringLiteral("toml"), QStringLiteral("ini"), QStringLiteral("conf"), QStringLiteral("cfg"),
        QStringLiteral("desktop"), QStringLiteral("xml"), QStringLiteral("html"), QStringLiteral("htm"),
        QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("js"), QStringLiteral("mjs"),
        QStringLiteral("ts"), QStringLiteral("jsx"), QStringLiteral("tsx"), QStringLiteral("py"),
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"), QStringLiteral("fish"),
        QStringLiteral("lua"), QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cpp"),
        QStringLiteral("hpp"), QStringLiteral("cc"), QStringLiteral("hh"), QStringLiteral("rs"),
        QStringLiteral("go"), QStringLiteral("java"), QStringLiteral("kt"), QStringLiteral("qml"),
        QStringLiteral("cmake"), QStringLiteral("sql"), QStringLiteral("csv"), QStringLiteral("tsv"),
        QStringLiteral("env"), QStringLiteral("gitignore"), QStringLiteral("service"), QStringLiteral("timer"),
        QStringLiteral("patch"), QStringLiteral("diff"), QStringLiteral("rst"), QStringLiteral("tex"),
    };
    if (kTextExts.contains(ext))
        return true;

    QMimeDatabase db;
    const QMimeType mt = db.mimeTypeForFile(fi, QMimeDatabase::MatchDefault);
    const QString mime = mt.name();
    if (mime.startsWith(QLatin1String("text/")) || mt.inherits(QStringLiteral("text/plain")))
        return true;

    static const QSet<QString> kTextMimes = {
        QStringLiteral("application/json"), QStringLiteral("application/xml"),
        QStringLiteral("application/javascript"), QStringLiteral("application/x-shellscript"),
        QStringLiteral("application/x-yaml"), QStringLiteral("application/toml"),
        QStringLiteral("application/x-desktop"), QStringLiteral("application/x-zerosize"),
        QStringLiteral("application/sql"),
    };
    if (kTextMimes.contains(mime))
        return true;

    if (fi.size() == 0)
        return true;

    if (fi.size() <= 262144 && (mime == QLatin1String("application/octet-stream") || mime.isEmpty())) {
        QFile probe(fi.absoluteFilePath());
        if (probe.open(QIODevice::ReadOnly)) {
            const QByteArray sample = probe.read(4096);
            return !sample.contains('\0');
        }
    }
    return false;
}

QVariantMap AppController::readTextFile(const QString& path) const {
    const QFileInfo fi(path);
    const auto* i18n = I18n::instance();
    if (!fi.exists() || fi.isDir()) {
        return {
            { QStringLiteral("ok"), false },
            { QStringLiteral("content"), QString() },
            { QStringLiteral("readOnly"), true },
            { QStringLiteral("error"), i18n->tr(QStringLiteral("text_load_error")) },
        };
    }

    constexpr qint64 kMaxTextBytes = 5LL * 1024LL * 1024LL;
    if (fi.size() > kMaxTextBytes) {
        return {
            { QStringLiteral("ok"), false },
            { QStringLiteral("content"), QString() },
            { QStringLiteral("readOnly"), true },
            { QStringLiteral("error"), i18n->tr(QStringLiteral("text_too_large")) },
        };
    }

    QFile f(fi.absoluteFilePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return {
            { QStringLiteral("ok"), false },
            { QStringLiteral("content"), QString() },
            { QStringLiteral("readOnly"), true },
            { QStringLiteral("error"), f.errorString().isEmpty() ? i18n->tr(QStringLiteral("text_load_error")) : f.errorString() },
        };
    }

    const QByteArray raw = f.readAll();
    const bool readOnly = !fi.isWritable();
    return {
        { QStringLiteral("ok"), true },
        { QStringLiteral("content"), QString::fromUtf8(raw) },
        { QStringLiteral("readOnly"), readOnly },
        { QStringLiteral("error"), QString() },
    };
}

QVariantMap AppController::writeTextFile(const QString& path, const QString& content) const {
    const QFileInfo fi(path);
    const auto* i18n = I18n::instance();
    const QByteArray utf8 = content.toUtf8();

    auto writeViaPkexec = [&]() -> QVariantMap {
        const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
        if (pkexec.isEmpty()) {
            return {
                { QStringLiteral("ok"), false },
                { QStringLiteral("cancelled"), false },
                { QStringLiteral("error"), i18n->tr(QStringLiteral("text_save_error")) },
            };
        }
        QProcess proc;
        proc.start(pkexec, {
            QStringLiteral("/bin/sh"),
            QStringLiteral("-c"),
            QStringLiteral("cat > \"$1\""),
            QStringLiteral("nest-pkexec-write"),
            path
        });
        if (!proc.waitForStarted(5000)) {
            return {
                { QStringLiteral("ok"), false },
                { QStringLiteral("cancelled"), false },
                { QStringLiteral("error"), proc.errorString().isEmpty() ? i18n->tr(QStringLiteral("text_save_error")) : proc.errorString() },
            };
        }
        proc.write(utf8);
        proc.closeWriteChannel();
        if (!proc.waitForFinished(120000)) {
            proc.kill();
            return {
                { QStringLiteral("ok"), false },
                { QStringLiteral("cancelled"), false },
                { QStringLiteral("error"), i18n->tr(QStringLiteral("text_save_error")) },
            };
        }
        if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0)
            return { { QStringLiteral("ok"), true }, { QStringLiteral("cancelled"), false }, { QStringLiteral("error"), QString() } };

        const QString errOut = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        const bool cancelled = (proc.exitCode() == 126 || proc.exitCode() == 127 || isUserCancelledAuthMessage(errOut));
        return {
            { QStringLiteral("ok"), false },
            { QStringLiteral("cancelled"), cancelled },
            { QStringLiteral("error"), cancelled ? QString() : (errOut.isEmpty() ? i18n->tr(QStringLiteral("text_save_error")) : errOut) },
        };
    };

    if (fi.exists() && !fi.isWritable())
        return writeViaPkexec();

    if (fi.isSymLink()) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (f.error() == QFileDevice::PermissionsError)
                return writeViaPkexec();
            return {
                { QStringLiteral("ok"), false },
                { QStringLiteral("cancelled"), false },
                { QStringLiteral("error"), f.errorString().isEmpty() ? i18n->tr(QStringLiteral("text_save_error")) : f.errorString() },
            };
        }
        if (f.write(utf8) != utf8.size()) {
            return {
                { QStringLiteral("ok"), false },
                { QStringLiteral("cancelled"), false },
                { QStringLiteral("error"), f.errorString() },
            };
        }
        f.close();
        return { { QStringLiteral("ok"), true }, { QStringLiteral("cancelled"), false }, { QStringLiteral("error"), QString() } };
    }

    QSaveFile save(path);
    if (!save.open(QIODevice::WriteOnly)) {
        if (save.error() == QFileDevice::PermissionsError || !QFileInfo(fi.absolutePath()).isWritable())
            return writeViaPkexec();
        return {
            { QStringLiteral("ok"), false },
            { QStringLiteral("cancelled"), false },
            { QStringLiteral("error"), save.errorString().isEmpty() ? i18n->tr(QStringLiteral("text_save_error")) : save.errorString() },
        };
    }
    if (save.write(utf8) != utf8.size() || !save.commit()) {
        if (save.error() == QFileDevice::PermissionsError)
            return writeViaPkexec();
        return {
            { QStringLiteral("ok"), false },
            { QStringLiteral("cancelled"), false },
            { QStringLiteral("error"), save.errorString().isEmpty() ? i18n->tr(QStringLiteral("text_save_error")) : save.errorString() },
        };
    }
    return { { QStringLiteral("ok"), true }, { QStringLiteral("cancelled"), false }, { QStringLiteral("error"), QString() } };
}

QString AppController::parentDir(const QString& path) const {
    if (path.isEmpty())
        return {};
    return QFileInfo(path).absolutePath();
}

QSize AppController::cappedImageSourceSize(const QString& path, int maxDim) const {
    const int cap = std::max(64, maxDim);
    if (path.isEmpty())
        return {};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize sz = reader.size();
    if (!sz.isValid() || sz.isEmpty())
        return QSize(cap, cap);
    if (sz.width() <= cap && sz.height() <= cap)
        return sz;
    sz.scale(cap, cap, Qt::KeepAspectRatio);
    return QSize(std::max(1, sz.width()), std::max(1, sz.height()));
}

QVariantMap AppController::inspectAddressTarget(const QString& rawPath) const {
    QString p = rawPath.trimmed();
    if (p.size() >= 2 && ((p.startsWith(QLatin1Char('"')) && p.endsWith(QLatin1Char('"')))
                          || (p.startsWith(QLatin1Char('\'')) && p.endsWith(QLatin1Char('\''))))) {
        p = p.mid(1, p.size() - 2).trimmed();
    }
    if (p.isEmpty())
        return { { QStringLiteral("kind"), QStringLiteral("missing") }, { QStringLiteral("path"), QString() } };
    if (p.startsWith(QLatin1String("trash://")) || p.startsWith(QLatin1String("recent://"))
        || p.startsWith(QLatin1String("plugin://")) || ArchiveHelper::isArchiveUri(p)) {
        return { { QStringLiteral("kind"), QStringLiteral("dir") }, { QStringLiteral("path"), p } };
    }
    if (p.startsWith(QLatin1String("file://")))
        p = QUrl(p).toLocalFile();
    if (p == QLatin1String("~"))
        p = QDir::homePath();
    else if (p.startsWith(QLatin1String("~/")))
        p = QDir::homePath() + p.mid(1);
    p = QDir::cleanPath(p);

    const QFileInfo fi(p);
    if (fi.exists() && fi.isDir())
        return { { QStringLiteral("kind"), QStringLiteral("dir") }, { QStringLiteral("path"), fi.absoluteFilePath() } };
    if (fi.exists() && fi.isFile()) {
        return {
            { QStringLiteral("kind"), QStringLiteral("file") },
            { QStringLiteral("path"), fi.absoluteFilePath() },
            { QStringLiteral("parentDir"), fi.absolutePath() },
            { QStringLiteral("name"), fi.fileName() },
        };
    }
    return { { QStringLiteral("kind"), QStringLiteral("missing") }, { QStringLiteral("path"), p } };
}

void AppController::applyWindowBlur(QWindow* window, bool enabled, int cornerRadius) const {
    nest::core::applyWindowBlur(window, enabled, cornerRadius);
}

void AppController::openDetachedMedia(const QString& path, int positionMs, bool muted) {
    if (path.isEmpty())
        return;
    QStringList args{ QStringLiteral("--new-window"), QStringLiteral("--media"), path };
    if (positionMs > 0)
        args << QStringLiteral("--pos") << QString::number(positionMs);
    if (muted)
        args << QStringLiteral("--muted");
    QProcess::startDetached(QCoreApplication::applicationFilePath(), args);
}

namespace {

constexpr QLatin1StringView kArchiveUriMime("application/x-nest-archive-uris");

QString archiveDisplayName(const QString& uri) {
    const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(uri);
    if (!parts.valid)
        return uri;
    const QString innerName = QFileInfo(parts.innerPath).fileName();
    if (!innerName.isEmpty())
        return innerName;
    return QFileInfo(parts.archivePath).fileName();
}

QString decodeLocalFileEntry(const QString& line) {
    QString trimmed = line.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
        return {};
    if (trimmed.startsWith(QLatin1Char('/'))) {
        if (QFileInfo::exists(trimmed) || QFileInfo(trimmed).isSymLink())
            return QDir::cleanPath(trimmed);
        return {};
    }
    QUrl u = QUrl::fromEncoded(trimmed.toUtf8(), QUrl::TolerantMode);
    if (!u.isLocalFile())
        u = QUrl(trimmed);
    if (u.isLocalFile())
        return QDir::cleanPath(u.toLocalFile());
    return {};
}

QString clipboardSignature(bool isCut, const QStringList& local, const QStringList& archive) {
    return (isCut ? QStringLiteral("1:") : QStringLiteral("0:"))
        + local.join(QLatin1Char('\n')) + QStringLiteral("|") + archive.join(QLatin1Char('\n'));
}

bool readWaylandClipboardFallback(bool* outIsCut, QStringList* outLocal, bool* outHasImage = nullptr,
    QByteArray* outImageBytes = nullptr, QString* outImageExt = nullptr, bool fetchImage = false) {
    if (outHasImage)
        *outHasImage = false;
    if (!QGuiApplication::platformName().contains(QLatin1String("wayland"), Qt::CaseInsensitive))
        return false;
    const QString wlPaste = QStandardPaths::findExecutable(QStringLiteral("wl-paste"));
    if (wlPaste.isEmpty())
        return false;

    QProcess listProc;
    listProc.start(wlPaste, { QStringLiteral("--list-types") });
    if (!listProc.waitForFinished(120) || listProc.exitCode() != 0)
        return false;
    const QStringList types = QString::fromUtf8(listProc.readAllStandardOutput())
        .split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);

    QString gnomeType;
    QString uriListType;
    QString plainType;
    QString imageType;
    QString imageExt;
    bool hasKdeCut = false;
    for (const QString& rawT : types) {
        const QString t = rawT.trimmed();
        if (t == QLatin1String("x-special/gnome-copied-files") || t == QLatin1String("x-special/mate-copied-files")
            || t == QLatin1String("x-special/nemo-copied-files")) {
            if (gnomeType.isEmpty())
                gnomeType = t;
        } else if (t == QLatin1String("text/uri-list") || t.startsWith(QLatin1String("text/uri-list;"))) {
            if (uriListType.isEmpty())
                uriListType = t;
        } else if (t == QLatin1String("application/x-kde-cutselection")) {
            hasKdeCut = true;
        } else if (t == QLatin1String("text/plain;charset=utf-8") || t == QLatin1String("text/plain")) {
            if (plainType.isEmpty())
                plainType = t;
        } else if (t == QLatin1String("image/png")) {
            imageType = t;
            imageExt = QStringLiteral("png");
        } else if (imageType.isEmpty() && (t == QLatin1String("image/jpeg") || t == QLatin1String("image/jpg"))) {
            imageType = t;
            imageExt = QStringLiteral("jpg");
        } else if (imageType.isEmpty() && t == QLatin1String("image/webp")) {
            imageType = t;
            imageExt = QStringLiteral("webp");
        } else if (imageType.isEmpty() && t == QLatin1String("image/bmp")) {
            imageType = t;
            imageExt = QStringLiteral("bmp");
        }
    }

    if (outHasImage && !imageType.isEmpty())
        *outHasImage = true;

    if (!gnomeType.isEmpty() || !uriListType.isEmpty() || !plainType.isEmpty()) {
        QMimeData synth;
        auto fetchMime = [&wlPaste, &synth](const QString& mimeType, bool asPlainText = false) {
            QProcess p;
            p.start(wlPaste, { QStringLiteral("--no-newline"), QStringLiteral("--type"), mimeType });
            if (p.waitForFinished(180) && p.exitCode() == 0) {
                const QByteArray raw = p.readAllStandardOutput();
                if (asPlainText)
                    synth.setText(QString::fromUtf8(raw));
                else
                    synth.setData(mimeType, raw);
            }
        };
        if (!gnomeType.isEmpty())
            fetchMime(gnomeType);
        if (!uriListType.isEmpty())
            fetchMime(uriListType);
        if (hasKdeCut)
            fetchMime(QStringLiteral("application/x-kde-cutselection"));

        QStringList dummyArchive;
        AppController::parseClipboardData(&synth, outIsCut, outLocal, &dummyArchive);
        if (!outLocal->isEmpty())
            return true;
    }

    if (fetchImage && !imageType.isEmpty() && outImageBytes && outImageExt) {
        QProcess p;
        p.start(wlPaste, { QStringLiteral("--no-newline"), QStringLiteral("--type"), imageType });
        if (p.waitForFinished(600) && p.exitCode() == 0) {
            const QByteArray raw = p.readAllStandardOutput();
            if (!raw.isEmpty()) {
                *outImageBytes = raw;
                *outImageExt = imageExt;
                return true;
            }
        }
    }
    return false;
}

bool readQtClipboardImage(const QClipboard* cb, const QMimeData* mime, QByteArray* outBytes, QString* outExt) {
    if (!mime)
        return false;
    static const QList<QPair<QString, QString>> kFormats = {
        { QStringLiteral("image/png"), QStringLiteral("png") },
        { QStringLiteral("image/jpeg"), QStringLiteral("jpg") },
        { QStringLiteral("image/jpg"), QStringLiteral("jpg") },
        { QStringLiteral("image/webp"), QStringLiteral("webp") },
        { QStringLiteral("image/bmp"), QStringLiteral("bmp") },
        { QStringLiteral("image/gif"), QStringLiteral("gif") },
    };
    for (const auto& pair : kFormats) {
        if (mime->hasFormat(pair.first)) {
            const QByteArray data = mime->data(pair.first);
            if (!data.isEmpty()) {
                *outBytes = data;
                *outExt = pair.second;
                return true;
            }
        }
    }
    if (mime->hasImage()) {
        QImage img = qvariant_cast<QImage>(mime->imageData());
        if (img.isNull() && cb)
            img = cb->image();
        if (!img.isNull()) {
            QByteArray pngBytes;
            QBuffer buf(&pngBytes);
            buf.open(QIODevice::WriteOnly);
            if (img.save(&buf, "PNG") && !pngBytes.isEmpty()) {
                *outBytes = pngBytes;
                *outExt = QStringLiteral("png");
                return true;
            }
        }
    }
    return false;
}

bool hasQtClipboardImage(const QMimeData* mime) {
    if (!mime)
        return false;
    if (mime->hasImage())
        return true;
    for (const QString& fmt : mime->formats()) {
        if (fmt.startsWith(QLatin1String("image/"), Qt::CaseInsensitive))
            return true;
    }
    return false;
}

QString uniqueLocalFilePath(const QString& destDir, const QString& desiredName) {
    const QDir dir(destDir);
    const QString candidate = dir.filePath(desiredName);
    if (!QFileInfo::exists(candidate) && !QFileInfo(candidate).isSymLink())
        return candidate;
    const QFileInfo fi(desiredName);
    const QString stem = fi.completeBaseName();
    const QString ext = fi.suffix();
    for (int i = 2; i < 10000; ++i) {
        const QString alt = ext.isEmpty()
            ? QStringLiteral("%1_%2").arg(stem).arg(i)
            : QStringLiteral("%1_%2.%3").arg(stem).arg(i).arg(ext);
        const QString full = dir.filePath(alt);
        if (!QFileInfo::exists(full) && !QFileInfo(full).isSymLink())
            return full;
    }
    return candidate;
}

} // namespace

void AppController::parseUriListBytes(const QByteArray& raw, QStringList* outLocal) {
    if (!outLocal)
        return;
    const QString text = QString::fromUtf8(raw);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QString p = decodeLocalFileEntry(line);
        if (!p.isEmpty() && !outLocal->contains(p))
            outLocal->append(p);
    }
}

void AppController::parseClipboardData(const QMimeData* mime, bool* outIsCut, QStringList* outLocal, QStringList* outArchive) {
    *outIsCut = false;
    outLocal->clear();
    outArchive->clear();
    if (!mime)
        return;

    if (mime->hasFormat(kArchiveUriMime)) {
        const QString raw = QString::fromUtf8(mime->data(kArchiveUriMime));
        for (const QString& line : raw.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts)) {
            const QString trimmed = line.trimmed();
            if (ArchiveHelper::isArchiveUri(trimmed) && !outArchive->contains(trimmed))
                outArchive->append(trimmed);
        }
    }

    for (const QString& gnomeMime : { QStringLiteral("x-special/gnome-copied-files"),
             QStringLiteral("x-special/mate-copied-files"), QStringLiteral("x-special/nemo-copied-files") }) {
        if (!mime->hasFormat(gnomeMime))
            continue;
        const QString raw = QString::fromUtf8(mime->data(gnomeMime));
        const QStringList lines = raw.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
        if (!lines.isEmpty()) {
            const QString head = lines.first().trimmed().toLower();
            int startIdx = 0;
            if (head == QLatin1String("cut") || head == QLatin1String("copy")) {
                if (head == QLatin1String("cut") && outArchive->isEmpty())
                    *outIsCut = true;
                startIdx = 1;
            }
            for (int i = startIdx; i < lines.size(); ++i) {
                const QString p = decodeLocalFileEntry(lines.at(i));
                if (!p.isEmpty() && !outLocal->contains(p))
                    outLocal->append(p);
            }
            if (!outLocal->isEmpty())
                break;
        }
    }

    if (outLocal->isEmpty()) {
        if (mime->data(QStringLiteral("application/x-kde-cutselection")).trimmed() == "1" && outArchive->isEmpty())
            *outIsCut = true;

        if (mime->hasUrls()) {
            for (const QUrl& u : mime->urls()) {
                if (u.isLocalFile()) {
                    const QString clean = QDir::cleanPath(u.toLocalFile());
                    if (!clean.isEmpty() && !outLocal->contains(clean))
                        outLocal->append(clean);
                }
            }
        }
        if (outLocal->isEmpty()) {
            const QStringList fmts = mime->formats();
            for (const QString& fmt : fmts) {
                if (fmt == QLatin1String("text/uri-list") || fmt.startsWith(QLatin1String("text/uri-list;"))
                    || fmt == QLatin1String("code/file-list")) {
                    parseUriListBytes(mime->data(fmt), outLocal);
                }
            }
        }
    }
}

void AppController::refreshClipboard() {
    refreshClipboardState();
}

void AppController::refreshClipboardState() {
    m_hasClipboardFiles = false;
    m_hasClipboardImage = false;
    m_clipboardBannerVisible = false;
    m_clipboardIsCut = false;
    m_clipboardCount = 0;
    m_clipboardFirstName.clear();
    m_cutPaths.clear();

    const QClipboard* cb = QGuiApplication::clipboard();
    const QMimeData* mime = cb ? cb->mimeData() : nullptr;

    QStringList localPaths;
    QStringList archivePaths;
    bool isCut = false;
    bool waylandHasImg = false;
    if (mime)
        parseClipboardData(mime, &isCut, &localPaths, &archivePaths);
    if (localPaths.isEmpty() && archivePaths.isEmpty())
        readWaylandClipboardFallback(&isCut, &localPaths, &waylandHasImg);

    m_hasClipboardImage = hasQtClipboardImage(mime) || waylandHasImg;

    if (!localPaths.isEmpty() || !archivePaths.isEmpty()) {
        const QString sig = clipboardSignature(isCut && archivePaths.isEmpty(), localPaths, archivePaths);
        const bool dismissedSame = (!m_lastDismissedClipSig.isEmpty() && m_lastDismissedClipSig == sig);
        if (!dismissedSame)
            m_lastDismissedClipSig.clear();

        m_hasClipboardFiles = true;
        m_clipboardBannerVisible = !dismissedSame;
        m_clipboardIsCut = isCut && archivePaths.isEmpty();
        m_clipboardCount = static_cast<int>(localPaths.size() + archivePaths.size());
        m_clipboardFirstName = !archivePaths.isEmpty()
            ? archiveDisplayName(archivePaths.first())
            : QFileInfo(localPaths.first()).fileName();
        if (m_clipboardIsCut) {
            for (const QString& p : std::as_const(localPaths))
                m_cutPaths.insert(p);
        }
    } else {
        m_lastDismissedClipSig.clear();
    }

    emit clipboardChanged();
}

void AppController::clearClipboard() {
    m_lastDismissedClipSig.clear();
    if (auto* cb = QGuiApplication::clipboard())
        cb->clear();
    m_hasClipboardFiles = false;
    m_hasClipboardImage = false;
    m_clipboardBannerVisible = false;
    m_clipboardIsCut = false;
    m_clipboardCount = 0;
    m_clipboardFirstName.clear();
    m_cutPaths.clear();
    m_pendingImageBytes.clear();
    emit clipboardChanged();
}

void AppController::copyToClipboard(const QStringList& paths, bool isCut) {
    if (paths.isEmpty())
        return;

    QClipboard* cb = QGuiApplication::clipboard();
    if (!cb)
        return;

    m_lastDismissedClipSig.clear();

    QStringList localPaths;
    QStringList archivePaths;
    for (const QString& p : paths) {
        if (ArchiveHelper::isArchiveUri(p))
            archivePaths.append(p);
        else if (!p.isEmpty())
            localPaths.append(QDir::cleanPath(p));
    }
    if (localPaths.isEmpty() && archivePaths.isEmpty())
        return;

    const bool effectiveCut = isCut && archivePaths.isEmpty();
    auto* mime = new QMimeData();

    if (!localPaths.isEmpty()) {
        QList<QUrl> urls;
        QStringList gnomeLines;
        gnomeLines.append(effectiveCut ? QStringLiteral("cut") : QStringLiteral("copy"));
        for (const QString& p : std::as_const(localPaths)) {
            const QUrl u = QUrl::fromLocalFile(p);
            urls.append(u);
            gnomeLines.append(QString::fromUtf8(u.toEncoded()));
        }
        mime->setUrls(urls);
        mime->setData(QStringLiteral("x-special/gnome-copied-files"), gnomeLines.join(QLatin1Char('\n')).toUtf8());
        if (effectiveCut)
            mime->setData(QStringLiteral("application/x-kde-cutselection"), QByteArrayLiteral("1"));
    }

    if (!archivePaths.isEmpty())
        mime->setData(kArchiveUriMime, archivePaths.join(QLatin1Char('\n')).toUtf8());

    mime->setText(paths.join(QLatin1Char('\n')));

    cb->setMimeData(mime);
    refreshClipboardState();
    if (!m_showClipboardBanner && m_clipboardBannerVisible) {
        m_clipboardBannerVisible = false;
        emit clipboardChanged();
    }
    if (!m_showClipboardBanner) {
        emit toastMessage(effectiveCut
            ? I18n::instance()->tr(QStringLiteral("toast_cut"))
            : I18n::instance()->tr(QStringLiteral("toast_copied")));
    }
}

void AppController::transferOrExtractPaths(const QStringList& paths, const QString& destDir, FileOpsManager* ops,
    bool copyMode) {
    if (!ops || paths.isEmpty() || destDir.isEmpty() || destDir == QLatin1String("trash:///")
        || destDir == QLatin1String("recent:///") || ArchiveHelper::isArchiveUri(destDir)) {
        return;
    }

    QStringList localPaths;
    QHash<QString, QStringList> archiveEntryGroups;
    QStringList fullArchives;

    for (const QString& p : paths) {
        if (ArchiveHelper::isArchiveUri(p)) {
            const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(p);
            if (!parts.valid)
                continue;
            if (parts.innerPath.isEmpty())
                fullArchives.append(parts.archivePath);
            else
                archiveEntryGroups[parts.archivePath].append(parts.innerPath);
        } else if (!p.isEmpty()) {
            localPaths.append(QDir::cleanPath(p));
        }
    }

    if (!localPaths.isEmpty()) {
        if (copyMode)
            ops->copyFiles(localPaths, destDir);
        else
            ops->moveFiles(localPaths, destDir);
    }

    for (auto it = archiveEntryGroups.cbegin(); it != archiveEntryGroups.cend(); ++it)
        ops->extractArchiveEntries(it.key(), it.value(), destDir);

    for (const QString& arcPath : std::as_const(fullArchives))
        ops->extractArchive(arcPath, destDir);
}

QStringList AppController::extractDropPaths(const QList<QUrl>& urls, const QString& archiveMimeText) const {
    if (!archiveMimeText.trimmed().isEmpty()) {
        QStringList out;
        for (const QString& line : archiveMimeText.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QString trimmed = line.trimmed();
            if (ArchiveHelper::isArchiveUri(trimmed))
                out.append(trimmed);
        }
        if (!out.isEmpty())
            return out;
    }
    return urlsToLocalPaths(urls);
}

void AppController::pasteFromClipboard(const QString& destDir, FileOpsManager* ops) {
    if (!ops || destDir.isEmpty() || destDir == QLatin1String("trash:///")
        || destDir == QLatin1String("recent:///") || ArchiveHelper::isArchiveUri(destDir)) {
        return;
    }

    const QClipboard* cb = QGuiApplication::clipboard();
    const QMimeData* mime = cb ? cb->mimeData() : nullptr;

    bool isCut = false;
    QStringList localSources;
    QStringList archiveSources;
    if (mime)
        parseClipboardData(mime, &isCut, &localSources, &archiveSources);
    if (localSources.isEmpty() && archiveSources.isEmpty())
        readWaylandClipboardFallback(&isCut, &localSources);

    if (localSources.isEmpty() && archiveSources.isEmpty()) {
        QByteArray imgBytes;
        QString imgExt;
        bool hasImg = readQtClipboardImage(cb, mime, &imgBytes, &imgExt);
        if (!hasImg) {
            bool dummyImgFlag = false;
            readWaylandClipboardFallback(&isCut, &localSources, &dummyImgFlag, &imgBytes, &imgExt, true);
            hasImg = !imgBytes.isEmpty();
        }
        if (hasImg && !imgBytes.isEmpty()) {
            const QString ext = imgExt.isEmpty() ? QStringLiteral("png") : imgExt;
            const QString suggested = QStringLiteral("img_%1.%2")
                .arg(QDateTime::currentDateTime().toString(QStringLiteral("HHmmss")), ext);
            m_pendingImageBytes = imgBytes;
            m_pendingImageExt = ext;
            if (m_clipboardImagePasteMode == QLatin1String("prompt")) {
                emit clipboardImageNameRequested(destDir, suggested);
            } else {
                savePendingClipboardImage(destDir, suggested);
            }
        }
        return;
    }

    m_lastDismissedClipSig = clipboardSignature(isCut && archiveSources.isEmpty(), localSources, archiveSources);
    if (m_clipboardBannerVisible) {
        m_clipboardBannerVisible = false;
        emit clipboardChanged();
    }

    if (!archiveSources.isEmpty())
        transferOrExtractPaths(archiveSources, destDir, ops, true);

    if (!localSources.isEmpty()) {
        if (isCut) {
            ops->moveFiles(localSources, destDir);
            if (auto* mutableCb = QGuiApplication::clipboard())
                mutableCb->clear();
            m_clipboardBannerVisible = false;
            m_hasClipboardFiles = false;
            m_clipboardIsCut = false;
            m_clipboardCount = 0;
            m_clipboardFirstName.clear();
            m_cutPaths.clear();
            emit clipboardChanged();
        } else {
            ops->copyFiles(localSources, destDir);
        }
    }
}

void AppController::pasteAsSymlinksFromClipboard(const QString& destDir, FileOpsManager* ops) {
    if (!ops || destDir.isEmpty() || destDir == QLatin1String("trash:///")
        || destDir == QLatin1String("recent:///") || ArchiveHelper::isArchiveUri(destDir)) {
        return;
    }

    const QClipboard* cb = QGuiApplication::clipboard();
    const QMimeData* mime = cb ? cb->mimeData() : nullptr;

    QStringList localSources;
    QStringList archiveSources;
    bool isCut = false;
    if (mime)
        parseClipboardData(mime, &isCut, &localSources, &archiveSources);
    if (localSources.isEmpty() && archiveSources.isEmpty())
        readWaylandClipboardFallback(&isCut, &localSources, nullptr);

    if (localSources.isEmpty())
        return;

    m_lastDismissedClipSig = clipboardSignature(isCut && archiveSources.isEmpty(), localSources, archiveSources);
    if (m_clipboardBannerVisible) {
        m_clipboardBannerVisible = false;
        emit clipboardChanged();
    }

    ops->createSymlinks(localSources, destDir);
}

void AppController::copyTextToClipboard(const QString& text, const QString& toastOverride) {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
        const QString msg = toastOverride.trimmed().isEmpty()
            ? I18n::instance()->tr(QStringLiteral("toast_path_copied"))
            : toastOverride.trimmed();
        emit toastMessage(msg);
    }
}

bool AppController::savePendingClipboardImage(const QString& destDir, const QString& fileName) {
    if (m_pendingImageBytes.isEmpty() || destDir.isEmpty())
        return false;
    QString cleanName = fileName.trimmed();
    cleanName.replace(QLatin1Char('/'), QLatin1Char('_'));
    if (cleanName.isEmpty() || cleanName == QLatin1String(".") || cleanName == QLatin1String(".."))
        return false;
    const QString ext = m_pendingImageExt.isEmpty() ? QStringLiteral("png") : m_pendingImageExt;
    if (QFileInfo(cleanName).suffix().isEmpty())
        cleanName += QLatin1Char('.') + ext;

    const QString targetPath = uniqueLocalFilePath(destDir, cleanName);
    QSaveFile out(targetPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(m_pendingImageBytes) != m_pendingImageBytes.size() || !out.commit())
        return false;

    m_pendingImageBytes.clear();
    m_pendingImageExt.clear();
    emit clipboardImageSaved(destDir, targetPath);
    emit toastMessage(I18n::instance()->arg1(QStringLiteral("toast_pasted_done"), QFileInfo(targetPath).fileName()));
    return true;
}

bool AppController::isPathCut(const QString& path) const {
    return m_clipboardIsCut && m_cutPaths.contains(QDir::cleanPath(path));
}

QList<QUrl> AppController::pathsToUrls(const QStringList& paths) const {
    QList<QUrl> urls;
    urls.reserve(paths.size());
    for (const QString& p : paths)
        urls.append(QUrl::fromLocalFile(QDir::cleanPath(p)));
    return urls;
}

QStringList AppController::urlsToLocalPaths(const QList<QUrl>& urls) const {
    QStringList out;
    out.reserve(urls.size());
    for (const QUrl& u : urls) {
        if (u.isLocalFile())
            out.append(QDir::cleanPath(u.toLocalFile()));
    }
    return out;
}

static QString resolveDragIconForPath(const QString& itemPath, QString* outLabel, bool* outIsDir) {
    QString name;
    QString iconName = QStringLiteral("application-x-generic");
    bool dir = false;
    if (ArchiveHelper::isArchiveUri(itemPath)) {
        const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(itemPath);
        dir = parts.innerPath.endsWith(QLatin1Char('/'));
        name = QFileInfo(parts.innerPath).fileName();
        if (name.isEmpty()) {
            dir = false;
            name = QFileInfo(parts.archivePath).fileName();
            iconName = QStringLiteral("application-zip");
        } else if (dir) {
            iconName = QStringLiteral("inode-directory");
        } else {
            QMimeDatabase db;
            const QMimeType mt = db.mimeTypeForFile(name, QMimeDatabase::MatchExtension);
            if (!mt.iconName().isEmpty() && !mt.isDefault())
                iconName = mt.iconName();
            else if (!mt.genericIconName().isEmpty())
                iconName = mt.genericIconName();
        }
    } else {
        const QFileInfo fi(itemPath);
        name = fi.fileName();
        dir = fi.isDir();
        if (dir) {
            iconName = QStringLiteral("inode-directory");
        } else {
            QMimeDatabase db;
            const QMimeType mt = db.mimeTypeForFile(fi, QMimeDatabase::MatchDefault);
            if (!mt.iconName().isEmpty())
                iconName = mt.iconName();
            else if (!mt.genericIconName().isEmpty())
                iconName = mt.genericIconName();
        }
    }
    if (outLabel)
        *outLabel = name;
    if (outIsDir)
        *outIsDir = dir;
    return iconName;
}

void AppController::startExternalDrag(QObject* source, const QStringList& paths) {
    if (paths.isEmpty())
        return;
    QObject* owner = source ? source : static_cast<QObject*>(QGuiApplication::focusWindow());
    if (!owner)
        return;

    QStringList localPaths;
    QStringList archivePaths;
    for (const QString& p : paths) {
        if (ArchiveHelper::isArchiveUri(p))
            archivePaths.append(p);
        else if (!p.isEmpty())
            localPaths.append(QDir::cleanPath(p));
    }

    auto* drag = new QDrag(owner);
    auto* mime = new QMimeData();

    QList<QUrl> urls = pathsToUrls(localPaths);
    if (!archivePaths.isEmpty()) {
        mime->setData(kArchiveUriMime, archivePaths.join(QLatin1Char('\n')).toUtf8());
        if (archivePaths.size() <= 8) {
            qint64 totalTempBytes = 0;
            constexpr qint64 kMaxTempDragBytes = 32LL * 1024 * 1024;
            constexpr qint64 kMaxArchiveSyncSize = 64LL * 1024 * 1024;
            for (const QString& uri : std::as_const(archivePaths)) {
                const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(uri);
                if (!parts.valid || parts.innerPath.isEmpty())
                    continue;
                if (QFileInfo(parts.archivePath).size() > kMaxArchiveSyncSize)
                    continue;
                QString tempPath;
                bool needsPw = false;
                const QString pw = ArchiveHelper::archivePassword(parts.archivePath);
                if (ArchiveHelper::extractSingleFileToTemp(parts.archivePath, parts.innerPath, pw, &tempPath, &needsPw, nullptr)
                    && !tempPath.isEmpty()) {
                    const qint64 sz = QFileInfo(tempPath).size();
                    if (totalTempBytes + sz <= kMaxTempDragBytes) {
                        totalTempBytes += sz;
                        urls.append(QUrl::fromLocalFile(tempPath));
                    }
                }
            }
        }
    }
    if (!urls.isEmpty())
        mime->setUrls(urls);
    drag->setMimeData(mime);

    const auto* tok = nest::theme::Tokens::instance();
    const qreal scale = tok->uiScale();
    const qreal dpr = QGuiApplication::focusWindow() ? QGuiApplication::focusWindow()->devicePixelRatio() : qApp->devicePixelRatio();

    const int iconPx = qRound(20 * scale);
    const int iconRenderPx = qRound(32 * scale * dpr);
    const int padX = qRound(14 * scale);
    const int pillH = qRound(40 * scale);
    const qreal rad = std::min<qreal>(tok->rounding()->large(), (pillH - 1.0) * 0.5);

    const auto* pal = nest::theme::Colours::instance()->palette();
    QColor bgCol = pal ? pal->m3surfaceContainerHigh() : QColor(42, 34, 28);
    bgCol.setAlphaF(0.95);
    QColor borderCol = pal ? pal->m3outlineVariant() : QColor(120, 110, 100);
    borderCol.setAlphaF(0.38);
    const QColor fgCol = pal ? pal->m3onSurface() : QColor(245, 238, 232);
    QColor extCol = fgCol;
    extCol.setAlphaF(0.58);
    const QColor badgeBg = pal ? pal->m3primaryContainer() : QColor(90, 60, 40);
    const QColor badgeFg = pal ? pal->m3onPrimaryContainer() : QColor(255, 225, 200);

    if (paths.size() > 1) {
        constexpr int kMaxMultiIcons = 8;
        QList<QImage> icons;
        QStringList seenKeys;
        icons.reserve(kMaxMultiIcons);
        seenKeys.reserve(kMaxMultiIcons);

        for (const QString& itemPath : paths) {
            if (icons.size() >= kMaxMultiIcons)
                break;
            const QString iconName = resolveDragIconForPath(itemPath, nullptr, nullptr);
            const QString key = IconProvider::canonicalIconKey(iconName, iconRenderPx);
            if (seenKeys.contains(key))
                continue;
            const QImage img = IconProvider::renderIconImage(iconName, iconRenderPx);
            if (img.isNull() || icons.contains(img)) {
                seenKeys.append(key);
                continue;
            }
            seenKeys.append(key);
            icons.append(img);
        }
        if (icons.isEmpty()) {
            const QImage fallback = IconProvider::renderIconImage(QStringLiteral("application-x-generic"), iconRenderPx);
            if (!fallback.isNull())
                icons.append(fallback);
        }

        const QFont bFont = tok->font()->label()->small();
        const QFontMetricsF bfm(bFont);
        const QString cntTxt = QString::number(paths.size());
        const int badgeH = qRound(20 * scale);
        const int badgeW = std::max(badgeH, static_cast<int>(std::ceil(bfm.horizontalAdvance(cntTxt))) + qRound(10 * scale));
        const int iconGap = qRound(4 * scale);
        const int badgeGap = qRound(12 * scale);
        const int iconsW = static_cast<int>(icons.size()) * iconPx
            + std::max(0, static_cast<int>(icons.size()) - 1) * iconGap;
        const int pillW = std::max(qRound(76 * scale), padX + iconsW + badgeGap + badgeW + padX);

        QPixmap pm(qRound(pillW * dpr), qRound(pillH * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);

        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.setBrush(bgCol);
        p.setPen(QPen(borderCol, 1.0));
        p.drawRoundedRect(QRectF(0.5, 0.5, pillW - 1.0, pillH - 1.0), rad, rad);

        const qreal iconY = (pillH - iconPx) / 2.0;
        for (int i = 0; i < icons.size(); ++i) {
            const qreal iconX = padX + i * (iconPx + iconGap);
            p.drawImage(QRectF(iconX, iconY, iconPx, iconPx), icons[i]);
        }

        const QRectF badgeRect(pillW - padX - badgeW, (pillH - badgeH) / 2.0, badgeW, badgeH);
        p.setBrush(badgeBg);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(badgeRect, badgeH * 0.5, badgeH * 0.5);
        p.setFont(bFont);
        p.setPen(badgeFg);
        p.drawText(badgeRect, Qt::AlignCenter, cntTxt);
        p.end();

        drag->setPixmap(pm);
        drag->setHotSpot(QPoint(qRound(12 * scale), pillH / 2));
        drag->exec(Qt::MoveAction | Qt::CopyAction, archivePaths.isEmpty() ? Qt::MoveAction : Qt::CopyAction);
        return;
    }

    QString label;
    bool isDir = false;
    const QString iconName = resolveDragIconForPath(paths.first(), &label, &isDir);

    QString baseName = label;
    QString ext;
    if (!isDir) {
        const int dotIdx = label.lastIndexOf(QLatin1Char('.'));
        if (dotIdx > 0 && dotIdx + 1 < label.size()) {
            baseName = label.left(dotIdx);
            ext = label.mid(dotIdx);
        }
    }

    const QImage iconImg = IconProvider::renderIconImage(iconName, iconRenderPx);
    const QFont font = tok->font()->label()->medium();
    const QFontMetricsF fm(font);
    const int gap = qRound(8 * scale);

    const qreal baseFullW = std::ceil(fm.horizontalAdvance(baseName));
    const qreal extFullW = ext.isEmpty() ? 0.0 : std::ceil(fm.horizontalAdvance(ext));
    const qreal totalTextW = baseFullW + extFullW + 2.0;
    const qreal maxAllowedTextW = std::round(240.0 * scale);
    const qreal textW = std::min(maxAllowedTextW, totalTextW);
    const int pillW = std::clamp(
        static_cast<int>(std::ceil(padX + iconPx + gap + textW + padX)),
        qRound(76 * scale),
        qRound(340 * scale));

    QPixmap pm(qRound(pillW * dpr), qRound(pillH * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setBrush(bgCol);
    p.setPen(QPen(borderCol, 1.0));
    p.drawRoundedRect(QRectF(0.5, 0.5, pillW - 1.0, pillH - 1.0), rad, rad);

    if (!iconImg.isNull())
        p.drawImage(QRectF(padX, (pillH - iconPx) / 2.0, iconPx, iconPx), iconImg);

    const qreal textX = padX + iconPx + gap;
    const qreal maxTextW = std::max<qreal>(32.0, pillW - textX - padX);
    QString drawnBase;
    QString drawnExt;
    if (totalTextW > maxTextW) {
        if (!ext.isEmpty() && extFullW < maxTextW - qRound(20 * scale)) {
            drawnBase = fm.elidedText(baseName, Qt::ElideRight, std::max<qreal>(0.0, maxTextW - extFullW));
            drawnExt = ext;
        } else {
            drawnBase = fm.elidedText(label, Qt::ElideRight, maxTextW);
            drawnExt.clear();
        }
    } else {
        drawnBase = baseName;
        drawnExt = ext;
    }

    p.setFont(font);
    p.setPen(fgCol);
    p.drawText(QRectF(textX, 0.0, maxTextW, pillH), Qt::AlignVCenter | Qt::AlignLeft, drawnBase);
    if (!drawnExt.isEmpty()) {
        const qreal baseAdvance = fm.horizontalAdvance(drawnBase);
        p.setPen(extCol);
        p.drawText(QRectF(textX + baseAdvance, 0.0, std::max<qreal>(0.0, maxTextW - baseAdvance), pillH),
                   Qt::AlignVCenter | Qt::AlignLeft, drawnExt);
    }
    p.end();

    drag->setPixmap(pm);
    drag->setHotSpot(QPoint(qRound(12 * scale), pillH / 2));
    drag->exec(Qt::MoveAction | Qt::CopyAction, archivePaths.isEmpty() ? Qt::MoveAction : Qt::CopyAction);
}

QString AppController::homePath() const {
    return QDir::homePath();
}

bool AppController::fileExists(const QString& path) const {
    return !path.isEmpty() && QFileInfo::exists(path);
}

bool AppController::isArchiveFile(const QString& path) {
    return ArchiveHelper::isArchiveFile(path);
}

bool AppController::isDiskImageFile(const QString& path) {
    if (path.isEmpty() || isArchiveUri(path))
        return false;
    const QFileInfo fi(path);
    const QString ext = fi.suffix().toLower();
    static const QSet<QString> kImageExts = {
        QStringLiteral("iso"), QStringLiteral("img"), QStringLiteral("udf"),
        QStringLiteral("nrg"), QStringLiteral("mdf"), QStringLiteral("dmg"),
    };
    return kImageExts.contains(ext);
}

void AppController::mountDiskImage(const QString& path) {
    if (path.isEmpty() || !QFileInfo::exists(path))
        return;
    const QString udisks = QStandardPaths::findExecutable(QStringLiteral("udisksctl"));
    if (udisks.isEmpty()) {
        emit errorMessage(I18n::instance()->tr(QStringLiteral("toast_image_mount_failed")));
        return;
    }
    QPointer<AppController> self(this);
    const QString imgPath = path;
    auto* thread = QThread::create([self, udisks, imgPath]() {
        QProcessEnvironment cEnv = QProcessEnvironment::systemEnvironment();
        cEnv.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));

        const QString lsblk = QStandardPaths::findExecutable(QStringLiteral("lsblk"));

        auto runCmd = [&](const QString& exe, const QStringList& args, int timeoutMs,
                          QString* outStdout, QString* outStderr) -> bool {
            QProcess p;
            p.setProcessEnvironment(cEnv);
            p.start(exe, args);
            if (!p.waitForFinished(timeoutMs)) {
                p.kill();
                p.waitForFinished(500);
                if (outStderr)
                    *outStderr = QStringLiteral("Process timed out");
                return false;
            }
            if (outStdout)
                *outStdout = QString::fromUtf8(p.readAllStandardOutput());
            if (outStderr)
                *outStderr = QString::fromUtf8(p.readAllStandardError());
            return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
        };

        struct BlkEntry {
            QString dev;
            QString fsType;
            QString mountPoint;
        };

        auto probeLoop = [&](const QString& loopDev) -> QList<BlkEntry> {
            QList<BlkEntry> res;
            if (lsblk.isEmpty())
                return res;
            QString out;
            if (!runCmd(lsblk, { QStringLiteral("-P"), QStringLiteral("-o"),
                    QStringLiteral("PATH,FSTYPE,MOUNTPOINT"), loopDev }, 3000, &out, nullptr))
                return res;
            static const QRegularExpression reField(QStringLiteral(R"re((\w+)="([^"]*)")re"));
            const QStringList lines = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            for (const QString& line : lines) {
                BlkEntry entry;
                auto it = reField.globalMatch(line);
                while (it.hasNext()) {
                    const auto m = it.next();
                    const QString k = m.captured(1);
                    const QString v = m.captured(2);
                    if (k == QLatin1String("PATH"))
                        entry.dev = v;
                    else if (k == QLatin1String("FSTYPE"))
                        entry.fsType = v.trimmed().toLower();
                    else if (k == QLatin1String("MOUNTPOINT"))
                        entry.mountPoint = v.trimmed();
                }
                if (!entry.dev.isEmpty())
                    res.append(entry);
            }
            return res;
        };

        auto mountLoopEntries = [&](const QString& loopDev, const QList<BlkEntry>& entries,
                                    QString* outMountPoint, QString* outErr) -> bool {
            for (const BlkEntry& e : entries) {
                if (!e.mountPoint.isEmpty()) {
                    *outMountPoint = e.mountPoint;
                    return true;
                }
            }

            QStringList candidates;
            // Prioritize optical filesystems (iso9660 / udf), then other filesystems, then whole loopDev
            for (const BlkEntry& e : entries) {
                if (e.fsType == QLatin1String("iso9660") || e.fsType == QLatin1String("udf"))
                    candidates.append(e.dev);
            }
            for (const BlkEntry& e : entries) {
                if (!e.fsType.isEmpty() && e.fsType != QLatin1String("swap") && !candidates.contains(e.dev))
                    candidates.append(e.dev);
            }
            if (!candidates.contains(loopDev))
                candidates.append(loopDev);

            QString lastMntErr;
            static const QRegularExpression reMnt(QStringLiteral(R"(Mounted\s+\S+\s+at\s+(.+?)\.?$)"));
            for (const QString& targetDev : std::as_const(candidates)) {
                QString mntOut, mntErr;
                if (runCmd(udisks, { QStringLiteral("mount"), QStringLiteral("-b"), targetDev },
                        15000, &mntOut, &mntErr)) {
                    const QRegularExpressionMatch mMnt = reMnt.match(mntOut.trimmed());
                    if (mMnt.hasMatch())
                        *outMountPoint = mMnt.captured(1).trimmed();
                    if (outMountPoint->isEmpty()) {
                        const QList<BlkEntry> after = probeLoop(targetDev);
                        for (const BlkEntry& e : after) {
                            if (!e.mountPoint.isEmpty()) {
                                *outMountPoint = e.mountPoint;
                                break;
                            }
                        }
                    }
                    return true;
                }
                lastMntErr = mntErr.trimmed();
            }
            if (outErr)
                *outErr = lastMntErr;
            return false;
        };

        auto findMountedOrAttachExistingLoop = [&](QString* outMountPoint) -> bool {
            const QString losetup = QStandardPaths::findExecutable(QStringLiteral("losetup"));
            if (losetup.isEmpty())
                return false;
            QString canonImg = QFileInfo(imgPath).canonicalFilePath();
            if (canonImg.isEmpty())
                canonImg = imgPath;
            QString loOut;
            if (!runCmd(losetup, { QStringLiteral("-j"), canonImg }, 3000, &loOut, nullptr))
                return false;
            static const QRegularExpression reLoDev(QStringLiteral(R"((/dev/loop\d+))"));
            auto it = reLoDev.globalMatch(loOut);
            QStringList existingLoops;
            while (it.hasNext()) {
                const QString d = it.next().captured(1);
                if (!existingLoops.contains(d))
                    existingLoops.append(d);
            }
            for (const QString& loopDev : existingLoops) {
                const QList<BlkEntry> entries = probeLoop(loopDev);
                for (const BlkEntry& e : entries) {
                    if (!e.mountPoint.isEmpty()) {
                        *outMountPoint = e.mountPoint;
                        return true;
                    }
                }
            }
            for (const QString& loopDev : existingLoops) {
                const QList<BlkEntry> entries = probeLoop(loopDev);
                QString unusedErr;
                if (mountLoopEntries(loopDev, entries, outMountPoint, &unusedErr))
                    return true;
            }
            return false;
        };

        auto setupAndMount = [&](bool noPartScan, QString* outMountPoint, QString* outErr) -> bool {
            QStringList setupArgs{ QStringLiteral("loop-setup"), QStringLiteral("-r") };
            if (noPartScan)
                setupArgs.append(QStringLiteral("--no-partition-scan"));
            setupArgs << QStringLiteral("-f") << imgPath;

            QString loopOut, loopErr;
            if (!runCmd(udisks, setupArgs, 15000, &loopOut, &loopErr)) {
                if (outErr)
                    *outErr = QStringLiteral("loop-setup failed: %1").arg(loopErr.trimmed());
                return false;
            }
            static const QRegularExpression reLoop(QStringLiteral(R"((/dev/loop\d+))"));
            const QRegularExpressionMatch mLoop = reLoop.match(loopOut);
            if (!mLoop.hasMatch()) {
                if (outErr)
                    *outErr = QStringLiteral("loop-setup did not return loop device: %1").arg(loopOut.trimmed());
                return false;
            }
            const QString loopDev = mLoop.captured(1);

            QList<BlkEntry> entries;
            for (int attempt = 0; attempt < 12; ++attempt) {
                entries = probeLoop(loopDev);
                bool hasMountOrFs = false;
                for (const BlkEntry& e : std::as_const(entries)) {
                    if (!e.mountPoint.isEmpty()) {
                        *outMountPoint = e.mountPoint;
                        return true;
                    }
                    if (!e.fsType.isEmpty() && e.fsType != QLatin1String("swap"))
                        hasMountOrFs = true;
                }
                if (hasMountOrFs)
                    break;
                QThread::msleep(200);
            }

            QString lastMntErr;
            if (mountLoopEntries(loopDev, entries, outMountPoint, &lastMntErr))
                return true;

            QString delOut, delErr;
            runCmd(udisks, { QStringLiteral("loop-delete"), QStringLiteral("-b"), loopDev }, 5000, &delOut, &delErr);
            if (outErr)
                *outErr = QStringLiteral("mount failed: %1").arg(lastMntErr);
            return false;
        };

        QString mountPoint;
        QString errMsg;
        bool ok = findMountedOrAttachExistingLoop(&mountPoint);
        if (!ok) {
            ok = setupAndMount(false, &mountPoint, &errMsg);
            if (!ok && !isUserCancelledAuthMessage(errMsg)) {
                QString retryErr;
                ok = setupAndMount(true, &mountPoint, &retryErr);
                if (!ok && !retryErr.isEmpty())
                    errMsg = retryErr;
            }
        }

        if (!ok) {
            if (isUserCancelledAuthMessage(errMsg))
                return;
            qWarning() << "AppController::mountDiskImage failed for" << imgPath << ":" << errMsg;
            if (self) {
                QMetaObject::invokeMethod(self, [self, errMsg]() {
                    if (self) {
                        const QString base = I18n::instance()->tr(QStringLiteral("toast_image_mount_failed"));
                        emit self->errorMessage(errMsg.isEmpty() ? base : (base + QLatin1Char('\n') + errMsg));
                    }
                }, Qt::QueuedConnection);
            }
            return;
        }

        if (self) {
            QMetaObject::invokeMethod(self, [self, mountPoint, imgPath]() {
                if (!self)
                    return;
                const QString name = QFileInfo(imgPath).fileName();
                emit self->toastMessage(I18n::instance()->arg1(QStringLiteral("toast_image_mounted"), name));
                if (!mountPoint.isEmpty())
                    emit self->diskImageMounted(mountPoint);
            }, Qt::QueuedConnection);
        }
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

bool AppController::isArchiveUri(const QString& uri) {
    return ArchiveHelper::isArchiveUri(uri);
}

QVariantList AppController::archiveFormats() const {
    return ArchiveHelper::supportedCreateFormats();
}

QString AppController::archiveFormatExtension(const QString& formatId) const {
    return ArchiveHelper::formatExtension(formatId);
}

QString AppController::makeArchiveUri(const QString& archivePath, const QString& innerPath) const {
    return ArchiveHelper::makeArchiveUri(archivePath, innerPath);
}

QVariantMap AppController::parseArchiveUri(const QString& uri) const {
    const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(uri);
    return {
        { QStringLiteral("valid"), parts.valid },
        { QStringLiteral("archivePath"), parts.archivePath },
        { QStringLiteral("innerPath"), parts.innerPath },
    };
}

QString AppController::archiveStemName(const QString& archivePath) const {
    return ArchiveHelper::archiveStemName(archivePath);
}

QVariantMap AppController::extractArchiveEntryToTemp(const QString& archivePath, const QString& innerPath) const {
    QString tempPath;
    bool needsPassword = false;
    QString err;
    const QString pw = ArchiveHelper::archivePassword(archivePath);
    const bool ok = ArchiveHelper::extractSingleFileToTemp(archivePath, innerPath, pw, &tempPath, &needsPassword, &err);
    return {
        { QStringLiteral("ok"), ok },
        { QStringLiteral("tempPath"), tempPath },
        { QStringLiteral("needsPassword"), needsPassword },
        { QStringLiteral("error"), err },
    };
}

void AppController::setArchivePassword(const QString& archivePath, const QString& password) const {
    ArchiveHelper::setArchivePassword(archivePath, password);
}

bool AppController::archiveNeedsHeaderPassword(const QString& archivePath) const {
    QList<ArchiveItemEntry> entries;
    bool needsPw = false;
    QString err;
    const QString pw = ArchiveHelper::archivePassword(archivePath);
    if (ArchiveHelper::listDirectory(archivePath, QString(), pw, &entries, &needsPw, &err))
        return false;
    return needsPw;
}

bool AppController::unlockArchiveHeader(const QString& archivePath, const QString& password) const {
    QList<ArchiveItemEntry> entries;
    bool needsPw = false;
    QString err;
    if (ArchiveHelper::listDirectory(archivePath, QString(), password, &entries, &needsPw, &err)) {
        ArchiveHelper::setArchivePassword(archivePath, password);
        return true;
    }
    return false;
}

bool AppController::archiveNeedsExtractPassword(const QString& archivePath) const {
    const QString clean = QDir::cleanPath(archivePath);
    if (!ArchiveHelper::isArchiveFile(clean))
        return false;
    const QString pw = ArchiveHelper::archivePassword(clean);
    bool headerEnc = false;
    if (!ArchiveHelper::hasEncryptedEntries(clean, pw, &headerEnc))
        return false;
    if (headerEnc || pw.isEmpty())
        return true;
    return !ArchiveHelper::verifyArchivePassword(clean, pw);
}

bool AppController::unlockArchiveForExtract(const QString& archivePath, const QString& password) const {
    const QString clean = QDir::cleanPath(archivePath);
    if (password.isEmpty())
        return false;
    if (ArchiveHelper::verifyArchivePassword(clean, password)) {
        ArchiveHelper::setArchivePassword(clean, password);
        return true;
    }
    ArchiveHelper::clearArchivePassword(clean);
    return false;
}

void AppController::launchExtractPicker(const QString& archivePath, const QString& innerSubPath) {
    const QString cleanArc = QDir::cleanPath(archivePath);
    const QString parent = QFileInfo(cleanArc).absolutePath();
    const QString stem = ArchiveHelper::archiveStemName(cleanArc);
    const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString resultFile = tmpDir + QStringLiteral("/nest-extract-") +
                               QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".txt");

    QStringList args{
        QStringLiteral("--save"),
        QStringLiteral("--extract-mode"),
        QStringLiteral("--suggested-name"), stem,
        QStringLiteral("--result-file"), resultFile,
        parent,
    };

    auto* proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
        [this, proc, resultFile, cleanArc, innerSubPath](int exitCode, QProcess::ExitStatus exitStatus) {
            QString destDir;
            QFile f(resultFile);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                destDir = QString::fromUtf8(f.readAll()).trimmed();
                f.close();
            }
            QFile::remove(resultFile);
            if (exitStatus == QProcess::NormalExit && exitCode == 0 && !destDir.isEmpty())
                emit extractPickerFinished(cleanArc, QDir::cleanPath(destDir), innerSubPath);
            proc->deleteLater();
        });
    connect(proc, &QProcess::errorOccurred, this, [proc, resultFile](QProcess::ProcessError) {
        QFile::remove(resultFile);
        proc->deleteLater();
    });
    proc->start(QCoreApplication::applicationFilePath(), args);
}

void AppController::setPickerConfig(const QString& mode, bool multiple, bool directory, bool extractMode,
    const QString& suggestedName, const QString& title, const QString& acceptLabel,
    const QVariantList& filters, int initialFilterIndex, const QString& parentWindow, const QString& resultFile) {
    m_pickerMode = mode;
    m_pickerMultiple = multiple;
    m_pickerDirectory = directory;
    m_pickerExtractMode = extractMode;
    m_pickerSuggestedName = suggestedName;
    m_pickerTitle = title;
    m_pickerAcceptLabel = acceptLabel;
    m_pickerFilters = filters;
    m_pickerInitialFilterIndex = std::max(0, initialFilterIndex);
    m_pickerParentWindow = parentWindow;
    m_pickerResultFile = resultFile;
}

void AppController::completePicker(const QStringList& paths) {
    QStringList clean;
    clean.reserve(paths.size());
    for (const QString& p : paths) {
        const QString c = QDir::cleanPath(p);
        if (!c.isEmpty())
            clean.append(c);
    }
    if (!m_pickerResultFile.isEmpty()) {
        QFile f(m_pickerResultFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            f.write((clean.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
            f.close();
        }
    }
    for (const QString& c : std::as_const(clean))
        std::fprintf(stdout, "%s\n", c.toUtf8().constData());
    std::fflush(stdout);
    QCoreApplication::exit(0);
}

void AppController::cancelPicker() {
    QCoreApplication::exit(1);
}

void AppController::applyPickerWindowGeometry(QWindow* window) const {
    if (window)
        window->setProperty("pickerPlaced", true);
}

QVariantMap AppController::layoutGridFileName(
    const QString& baseName, const QString& extension, const QFont& font, qreal maxWidth, int maxLines) const {
    const qreal w = std::max<qreal>(36.0, maxWidth);
    auto measureWidth = [&font](const QString& s) -> qreal {
        if (s.isEmpty())
            return 0.0;
        QTextLayout tl(s, font);
        tl.beginLayout();
        QTextLine ln = tl.createLine();
        if (ln.isValid())
            ln.setLineWidth(100000.0);
        tl.endLayout();
        return ln.isValid() ? ln.naturalTextWidth() : 0.0;
    };
    auto elideRightGrapheme = [&measureWidth](const QString& s, qreal limit, const QString& suffix) -> QString {
        if (s.isEmpty() || measureWidth(s + suffix) <= limit)
            return s;
        const QString ell = QStringLiteral("…");
        QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, s);
        QVector<int> bounds;
        while (true) {
            const int next = bf.toNextBoundary();
            if (next < 0)
                break;
            bounds.push_back(next);
        }
        int lo = 0;
        int hi = bounds.size() - 1;
        int bestPos = 0;
        while (lo <= hi) {
            const int mid = (lo + hi) >> 1;
            const int pos = bounds[mid];
            if (measureWidth(s.left(pos) + ell + suffix) <= limit) {
                bestPos = pos;
                lo = mid + 1;
            } else {
                hi = mid - 1;
            }
        }
        return (bestPos > 0) ? (s.left(bestPos).trimmed() + ell) : ell;
    };
    auto splitFirstLine = [&font, w](const QString& s, QString* outFirst, QString* outRest) {
        QTextLayout tl(s, font);
        QTextOption opt;
        opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        tl.setTextOption(opt);
        tl.beginLayout();
        QTextLine l1 = tl.createLine();
        if (l1.isValid())
            l1.setLineWidth(w);
        tl.endLayout();
        const int len = (l1.isValid() && l1.textLength() > 0) ? l1.textLength() : static_cast<int>(s.size());
        *outFirst = s.left(len).trimmed();
        *outRest = s.mid(len).trimmed();
    };

    const int limitLines = std::clamp(maxLines, 1, 3);
    QVariantList outLines;
    auto pushLine = [&outLines](const QString& b, const QString& e) {
        outLines.append(QVariantMap{
            { QStringLiteral("base"), b },
            { QStringLiteral("ext"), e },
        });
    };

    QString rem = baseName;
    for (int lineIdx = 0; lineIdx < limitLines; ++lineIdx) {
        if (measureWidth(rem + extension) <= w) {
            pushLine(rem, extension);
            break;
        }
        if (lineIdx == limitLines - 1) {
            if (!extension.isEmpty()) {
                const QString elidedBase = elideRightGrapheme(rem, w, extension);
                if (elidedBase != QStringLiteral("…") || lineIdx > 0)
                    pushLine(elidedBase, extension);
                else
                    pushLine(elideRightGrapheme(rem + extension, w, QString()), QString());
            } else {
                pushLine(elideRightGrapheme(rem, w, QString()), QString());
            }
            break;
        }
        if (!extension.isEmpty() && measureWidth(rem) <= w) {
            pushLine(rem, QString());
            pushLine(QString(), elideRightGrapheme(extension, w, QString()));
            break;
        }
        QString first, rest;
        splitFirstLine(rem, &first, &rest);
        if (rest.isEmpty()) {
            pushLine(elideRightGrapheme(rem, w, QString()), QString());
            if (!extension.isEmpty())
                pushLine(QString(), elideRightGrapheme(extension, w, QString()));
            break;
        }
        pushLine(first, QString());
        rem = rest;
    }

    return { { QStringLiteral("lines"), outLines } };
}

} // namespace nest::core
