#pragma once

#include <qfilesystemwatcher.h>
#include <qfont.h>
#include <qhash.h>
#include <qjsonobject.h>
#include <qlocalserver.h>
#include <qlocalsocket.h>
#include <qmimedata.h>
#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qset.h>
#include <qtimer.h>
#include <qurl.h>
#include <qvariant.h>
#include <qwindow.h>

#include "fileopsmanager.hpp"

class QQmlEngine;
class QJSEngine;
class QLocalSocket;

namespace nest::core {

class AppController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool hasClipboardFiles READ hasClipboardFiles NOTIFY clipboardChanged)
    Q_PROPERTY(bool hasClipboardPaste READ hasClipboardPaste NOTIFY clipboardChanged)
    Q_PROPERTY(bool clipboardBannerVisible READ clipboardBannerVisible NOTIFY clipboardChanged)
    Q_PROPERTY(bool clipboardIsCut READ clipboardIsCut NOTIFY clipboardChanged)
    Q_PROPERTY(int clipboardCount READ clipboardCount NOTIFY clipboardChanged)
    Q_PROPERTY(QString clipboardFirstName READ clipboardFirstName NOTIFY clipboardChanged)
    Q_PROPERTY(int windowWidth READ windowWidth WRITE setWindowWidth NOTIFY settingsChanged)
    Q_PROPERTY(int windowHeight READ windowHeight WRITE setWindowHeight NOTIFY settingsChanged)
    Q_PROPERTY(QString defaultViewMode READ defaultViewMode WRITE setDefaultViewMode NOTIFY settingsChanged)
    Q_PROPERTY(int defaultSortField READ defaultSortField WRITE setDefaultSortField NOTIFY settingsChanged)
    Q_PROPERTY(int defaultSortOrder READ defaultSortOrder WRITE setDefaultSortOrder NOTIFY settingsChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY settingsChanged)
    Q_PROPERTY(bool foldersFirst READ foldersFirst WRITE setFoldersFirst NOTIFY settingsChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY settingsChanged)
    Q_PROPERTY(QString themeVariant READ themeVariant WRITE setThemeVariant NOTIFY settingsChanged)
    Q_PROPERTY(QString themeContrast READ themeContrast WRITE setThemeContrast NOTIFY settingsChanged)
    Q_PROPERTY(bool useCaelestiaTheme READ useCaelestiaTheme WRITE setUseCaelestiaTheme NOTIFY settingsChanged)
    Q_PROPERTY(QString fontStyle READ fontStyle WRITE setFontStyle NOTIFY settingsChanged)
    Q_PROPERTY(QString pickerWindowMode READ pickerWindowMode WRITE setPickerWindowMode NOTIFY settingsChanged)
    Q_PROPERTY(bool saveSession READ saveSession WRITE setSaveSession NOTIFY settingsChanged)
    Q_PROPERTY(bool transparencyEnabled READ transparencyEnabled WRITE setTransparencyEnabled NOTIFY settingsChanged)
    Q_PROPERTY(int uiScale READ uiScale WRITE setUiScale NOTIFY settingsChanged)
    Q_PROPERTY(QString languageMode READ languageMode WRITE setLanguageMode NOTIFY settingsChanged)
    Q_PROPERTY(bool smartViewEnabled READ smartViewEnabled WRITE setSmartViewEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool showFileExtensions READ showFileExtensions WRITE setShowFileExtensions NOTIFY settingsChanged)
    Q_PROPERTY(bool showFileTypeColumn READ showFileTypeColumn WRITE setShowFileTypeColumn NOTIFY settingsChanged)
    Q_PROPERTY(bool showWindowControls READ showWindowControls WRITE setShowWindowControls NOTIFY settingsChanged)
    Q_PROPERTY(QString windowControlsMode READ windowControlsMode WRITE setWindowControlsMode NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap bookmarkIcons READ bookmarkIcons NOTIFY bookmarkIconsChanged)
    Q_PROPERTY(QString clipboardImagePasteMode READ clipboardImagePasteMode WRITE setClipboardImagePasteMode NOTIFY settingsChanged)
    Q_PROPERTY(bool showItemBackground READ showItemBackground WRITE setShowItemBackground NOTIFY settingsChanged)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled WRITE setAnimationsEnabled NOTIFY settingsChanged)
    Q_PROPERTY(qreal animationSpeed READ animationSpeed WRITE setAnimationSpeed NOTIFY settingsChanged)
    Q_PROPERTY(bool showClipboardBanner READ showClipboardBanner WRITE setShowClipboardBanner NOTIFY settingsChanged)
    Q_PROPERTY(bool compactContextMenu READ compactContextMenu WRITE setCompactContextMenu NOTIFY settingsChanged)
    Q_PROPERTY(bool showPermanentDelete READ showPermanentDelete WRITE setShowPermanentDelete NOTIFY settingsChanged)
    Q_PROPERTY(QString appColorMode READ appColorMode WRITE setAppColorMode NOTIFY settingsChanged)
    Q_PROPERTY(QString customAccentHex READ customAccentHex WRITE setCustomAccentHex NOTIFY settingsChanged)
    Q_PROPERTY(bool resumeAudioAfterVideo READ resumeAudioAfterVideo WRITE setResumeAudioAfterVideo NOTIFY settingsChanged)
    Q_PROPERTY(double mediaVolume READ mediaVolume WRITE setMediaVolume NOTIFY mediaVolumeChanged)
    Q_PROPERTY(QString windowMode READ windowMode WRITE setWindowMode NOTIFY settingsChanged)
    Q_PROPERTY(QString audioPlayerView READ audioPlayerView WRITE setAudioPlayerView NOTIFY settingsChanged)
    Q_PROPERTY(QString terminalApp READ terminalApp WRITE setTerminalApp NOTIFY settingsChanged)
    Q_PROPERTY(bool builtInTerminalEnabled READ builtInTerminalEnabled WRITE setBuiltInTerminalEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool showSidebarSettingsButton READ showSidebarSettingsButton WRITE setShowSidebarSettingsButton NOTIFY settingsChanged)
    Q_PROPERTY(QString sidebarSettingsPosition READ sidebarSettingsPosition WRITE setSidebarSettingsPosition NOTIFY settingsChanged)
    Q_PROPERTY(QString sidebarMode READ sidebarMode WRITE setSidebarMode NOTIFY settingsChanged)
    Q_PROPERTY(int sidebarWidth READ sidebarWidth WRITE setSidebarWidth NOTIFY settingsChanged)
    Q_PROPERTY(bool showTabBar READ showTabBar WRITE setShowTabBar NOTIFY settingsChanged)
    Q_PROPERTY(bool autoHideTabBar READ autoHideTabBar WRITE setAutoHideTabBar NOTIFY settingsChanged)
    Q_PROPERTY(bool transferTabsOnClose READ transferTabsOnClose WRITE setTransferTabsOnClose NOTIFY settingsChanged)
    Q_PROPERTY(QString viewerOpenMode READ viewerOpenMode WRITE setViewerOpenMode NOTIFY settingsChanged)
    Q_PROPERTY(bool pauseMediaOnTabSwitch READ pauseMediaOnTabSwitch WRITE setPauseMediaOnTabSwitch NOTIFY settingsChanged)
    Q_PROPERTY(bool allowSimultaneousAudio READ allowSimultaneousAudio WRITE setAllowSimultaneousAudio NOTIFY settingsChanged)
    Q_PROPERTY(bool showDuplicateAction READ showDuplicateAction WRITE setShowDuplicateAction NOTIFY settingsChanged)
    Q_PROPERTY(bool showCreateSymlinkAction READ showCreateSymlinkAction WRITE setShowCreateSymlinkAction NOTIFY settingsChanged)
    Q_PROPERTY(bool showSelectionBar READ showSelectionBar WRITE setShowSelectionBar NOTIFY settingsChanged)
    Q_PROPERTY(bool showNotificationsBar READ showNotificationsBar WRITE setShowNotificationsBar NOTIFY settingsChanged)
    Q_PROPERTY(bool showListColumnHeader READ showListColumnHeader WRITE setShowListColumnHeader NOTIFY settingsChanged)
    Q_PROPERTY(QString lastPickerOpenDir READ lastPickerOpenDir WRITE setLastPickerOpenDir NOTIFY settingsChanged)
    Q_PROPERTY(QString lastPickerSaveDir READ lastPickerSaveDir WRITE setLastPickerSaveDir NOTIFY settingsChanged)
    Q_PROPERTY(bool hasPkexec READ hasPkexec CONSTANT FINAL)
    Q_PROPERTY(bool ignoreDefaultViewerInExplorer READ ignoreDefaultViewerInExplorer WRITE setIgnoreDefaultViewerInExplorer NOTIFY settingsChanged)
    Q_PROPERTY(qreal scrollSpeed READ scrollSpeed WRITE setScrollSpeed NOTIFY settingsChanged)
    Q_PROPERTY(QString performanceProfile READ performanceProfile WRITE setPerformanceProfile NOTIFY settingsChanged)
    Q_PROPERTY(int componentUnloadDelayMs READ componentUnloadDelayMs NOTIFY settingsChanged)
    Q_PROPERTY(QString folderViewMode READ folderViewMode WRITE setFolderViewMode NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap folderPrefs READ folderPrefs NOTIFY folderPrefsChanged)
    Q_PROPERTY(QVariantList listColumnsConfig READ listColumnsConfig NOTIFY listColumnsConfigChanged)
    Q_PROPERTY(bool treeViewEnabled READ treeViewEnabled WRITE setTreeViewEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool singleClickOpen READ singleClickOpen WRITE setSingleClickOpen NOTIFY settingsChanged)
    Q_PROPERTY(int gridScale READ gridScale WRITE setGridScale NOTIFY gridScaleChanged)
    Q_PROPERTY(int listScale READ listScale WRITE setListScale NOTIFY listScaleChanged)
    Q_PROPERTY(bool showMediaBadges READ showMediaBadges WRITE setShowMediaBadges NOTIFY settingsChanged)
    Q_PROPERTY(bool showThumbnails READ showThumbnails WRITE setShowThumbnails NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap shortcuts READ shortcuts NOTIFY shortcutsChanged)
    Q_PROPERTY(QVariantList sidebarPlacesConfig READ sidebarPlacesConfig NOTIFY sidebarPlacesConfigChanged)
    Q_PROPERTY(QString driveSpaceMode READ driveSpaceMode WRITE setDriveSpaceMode NOTIFY settingsChanged)
    Q_PROPERTY(bool isDefaultFileManager READ isDefaultFileManager NOTIFY defaultFileManagerChanged)
    Q_PROPERTY(bool isDefaultMediaViewer READ isDefaultMediaViewer NOTIFY defaultMediaViewerChanged)
    Q_PROPERTY(bool isNestIconThemeActive READ isNestIconThemeActive NOTIFY iconThemeChanged)
    Q_PROPERTY(QString iconThemeScope READ iconThemeScope WRITE setIconThemeScope NOTIFY iconThemeChanged)
    Q_PROPERTY(int iconThemeRevision READ iconThemeRevision NOTIFY iconThemeChanged)
    Q_PROPERTY(bool nativeTilingWm READ nativeTilingWm CONSTANT FINAL)
    Q_PROPERTY(QStringList startupPaths READ startupPaths CONSTANT)
    Q_PROPERTY(QString startupViewMode READ startupViewMode CONSTANT)
    Q_PROPERTY(QStringList startupRevealPaths READ startupRevealPaths CONSTANT)
    Q_PROPERTY(QStringList startupPropertiesPaths READ startupPropertiesPaths CONSTANT)
    Q_PROPERTY(QString startupMediaPath READ startupMediaPath CONSTANT)
    Q_PROPERTY(int startupMediaPosMs READ startupMediaPosMs CONSTANT)
    Q_PROPERTY(bool startupMediaMuted READ startupMediaMuted CONSTANT)
    Q_PROPERTY(QString startupAudioPath READ startupAudioPath CONSTANT)
    Q_PROPERTY(bool startupAudioStandalone READ startupAudioStandalone CONSTANT)
    Q_PROPERTY(QString startupTextPath READ startupTextPath CONSTANT)
    Q_PROPERTY(QVariantMap startupTabState READ startupTabState CONSTANT)
    Q_PROPERTY(QString startupPluginViewerId READ startupPluginViewerId CONSTANT)
    Q_PROPERTY(QString startupPluginFilePath READ startupPluginFilePath CONSTANT)
    Q_PROPERTY(QString startupPluginPageUri READ startupPluginPageUri CONSTANT)
    Q_PROPERTY(bool startupStandalonePlugin READ startupStandalonePlugin CONSTANT)
    Q_PROPERTY(QString startupWindowTitle READ startupWindowTitle CONSTANT)
    Q_PROPERTY(QString startupWindowIcon READ startupWindowIcon CONSTANT)
    Q_PROPERTY(QString pickerMode READ pickerMode CONSTANT)
    Q_PROPERTY(bool isPickerMode READ isPickerMode CONSTANT)
    Q_PROPERTY(bool pickerMultiple READ pickerMultiple CONSTANT)
    Q_PROPERTY(bool pickerDirectory READ pickerDirectory CONSTANT)
    Q_PROPERTY(bool pickerExtractMode READ pickerExtractMode CONSTANT)
    Q_PROPERTY(QString pickerSuggestedName READ pickerSuggestedName CONSTANT)
    Q_PROPERTY(QString pickerTitle READ pickerTitle CONSTANT)
    Q_PROPERTY(QString pickerAcceptLabel READ pickerAcceptLabel CONSTANT)
    Q_PROPERTY(QVariantList pickerFilters READ pickerFilters CONSTANT)
    Q_PROPERTY(int pickerInitialFilterIndex READ pickerInitialFilterIndex CONSTANT)
    Q_PROPERTY(QString windowInstanceId READ windowInstanceId CONSTANT)
    Q_PROPERTY(QString windowRole READ windowRole WRITE setWindowRole NOTIFY windowRoleChanged)
    Q_PROPERTY(QString windowSubRole READ windowSubRole WRITE setWindowSubRole NOTIFY windowRoleChanged)

public:
    struct SidebarPlaceConfig {
        QString id;
        bool enabled = true;
    };

    static AppController* instance();
    static AppController* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    static bool trySendToExistingInstance(const QStringList& paths);
    static bool trySpawnWindowInExistingProcess(const QJsonObject& configJson, bool waitForPickerResult,
        int* outExitCode = nullptr, QStringList* outPaths = nullptr);
    static QString readSavedWindowMode();
    static void parseClipboardData(const QMimeData* mime, bool* outIsCut, QStringList* outLocal, QStringList* outArchive);
    static void parseUriListBytes(const QByteArray& raw, QStringList* outLocal);
    Q_INVOKABLE static bool isVisualMediaFile(const QString& path);
    Q_INVOKABLE static bool isAudioMediaFile(const QString& path);
    Q_INVOKABLE static bool isTextFile(const QString& path);
    Q_INVOKABLE static bool isAutoInAppTextFile(const QString& path);
    static QString resolveStandardPlacePath(const QString& id);
    static QString iconForStandardPlace(const QString& id);
    static QString labelForStandardPlace(const QString& id);
    static QStringList defaultHandledMimeTypes();
    static QStringList defaultMediaViewerMimeTypes();
    static QString desktopFileContent();

    void startIpcServer(const QString& initialRole = QStringLiteral("explorer"),
        const QString& initialSubRole = QString());
    [[nodiscard]] QString windowInstanceId() const { return m_windowInstanceId; }
    [[nodiscard]] QString windowRole() const { return m_windowRole; }
    void setWindowRole(const QString& role);
    [[nodiscard]] QString windowSubRole() const { return m_windowSubRole; }
    void setWindowSubRole(const QString& subRole);
    Q_INVOKABLE void unregisterInstance();
    Q_INVOKABLE void registerManagedWindow(QObject* window, QObject* winCfg);
    Q_INVOKABLE void unregisterWindow(QObject* window);
    Q_INVOKABLE void markWindowActivated(QObject* window);
    Q_INVOKABLE bool isPrimaryExplorerWindow(QObject* window) const;
    Q_INVOKABLE bool hasOtherExplorerWindow(const QString& callerInstanceId = QString()) const;
    Q_INVOKABLE bool sendTabsToOtherExplorer(const QVariantList& tabs,
        const QString& callerInstanceId = QString()) const;
    Q_INVOKABLE bool sendAudioToOtherExplorer(const QVariantMap& audioState,
        const QString& callerInstanceId = QString()) const;
    Q_INVOKABLE bool revealFileInExplorer(const QString& filePath,
        const QString& callerInstanceId = QString());
    Q_INVOKABLE bool notifyHandoffComplete(const QString& targetInstanceId, const QString& kind);
    Q_INVOKABLE void pauseMusicInOtherWindows(const QString& callerInstanceId = QString());
    Q_INVOKABLE void resumeMusicInOtherWindows(const QString& callerInstanceId = QString());
    Q_INVOKABLE void pauseMediaInOtherWindows(const QString& callerInstanceId = QString());
    Q_INVOKABLE void focusMainWindow(QWindow* window);
    Q_INVOKABLE void openNewExplorerWindow(const QString& path, const QString& viewMode = QString(),
        const QVariantMap& viewerState = QVariantMap());
    Q_INVOKABLE void openInSeparateWindow(const QString& kind, const QString& path,
        const QVariantMap& extra = QVariantMap());

    void setStartupPaths(const QStringList& paths) { m_startupPaths = paths; }
    [[nodiscard]] QStringList startupPaths() const { return m_startupPaths; }
    void setStartupViewMode(const QString& viewMode) { m_startupViewMode = viewMode; }
    [[nodiscard]] QString startupViewMode() const { return m_startupViewMode; }
    void setStartupRevealPaths(const QStringList& paths) { m_startupRevealPaths = paths; }
    [[nodiscard]] QStringList startupRevealPaths() const { return m_startupRevealPaths; }
    void setStartupPropertiesPaths(const QStringList& paths) { m_startupPropertiesPaths = paths; }
    [[nodiscard]] QStringList startupPropertiesPaths() const { return m_startupPropertiesPaths; }
    void setStartupMedia(const QString& path, int posMs, bool muted);
    [[nodiscard]] QString startupMediaPath() const { return m_startupMediaPath; }
    [[nodiscard]] int startupMediaPosMs() const { return m_startupMediaPosMs; }
    [[nodiscard]] bool startupMediaMuted() const { return m_startupMediaMuted; }
    void setStartupAudioPath(const QString& path, bool standalone = false) {
        m_startupAudioPath = path;
        m_startupAudioStandalone = standalone;
    }
    [[nodiscard]] QString startupAudioPath() const { return m_startupAudioPath; }
    [[nodiscard]] bool startupAudioStandalone() const { return m_startupAudioStandalone; }
    void setStartupTextPath(const QString& path) { m_startupTextPath = path; }
    [[nodiscard]] QString startupTextPath() const { return m_startupTextPath; }
    void setStartupTabState(const QVariantMap& state) { m_startupTabState = state; }
    [[nodiscard]] QVariantMap startupTabState() const { return m_startupTabState; }
    [[nodiscard]] QString startupPluginViewerId() const { return {}; }
    [[nodiscard]] QString startupPluginFilePath() const { return {}; }
    [[nodiscard]] QString startupPluginPageUri() const { return {}; }
    [[nodiscard]] bool startupStandalonePlugin() const { return false; }
    [[nodiscard]] QString startupWindowTitle() const { return {}; }
    [[nodiscard]] QString startupWindowIcon() const { return {}; }

    void setPickerConfig(const QString& mode, bool multiple, bool directory, bool extractMode,
        const QString& suggestedName, const QString& title, const QString& acceptLabel,
        const QVariantList& filters, int initialFilterIndex, const QString& parentWindow, const QString& resultFile);
    [[nodiscard]] QString pickerMode() const { return m_pickerMode; }
    [[nodiscard]] bool isPickerMode() const { return !m_pickerMode.isEmpty(); }
    [[nodiscard]] bool pickerMultiple() const { return m_pickerMultiple; }
    [[nodiscard]] bool pickerDirectory() const { return m_pickerDirectory; }
    [[nodiscard]] bool pickerExtractMode() const { return m_pickerExtractMode; }
    [[nodiscard]] QString pickerSuggestedName() const { return m_pickerSuggestedName; }
    [[nodiscard]] QString pickerTitle() const { return m_pickerTitle; }
    [[nodiscard]] QString pickerAcceptLabel() const { return m_pickerAcceptLabel; }
    [[nodiscard]] QVariantList pickerFilters() const { return m_pickerFilters; }
    [[nodiscard]] int pickerInitialFilterIndex() const { return m_pickerInitialFilterIndex; }
    [[nodiscard]] QString pickerParentWindow() const { return m_pickerParentWindow; }
    Q_INVOKABLE void completePicker(const QStringList& paths);
    Q_INVOKABLE void cancelPicker();
    Q_INVOKABLE void applyPickerWindowGeometry(QWindow* window) const;

    [[nodiscard]] bool hasClipboardFiles() const { return m_hasClipboardFiles; }
    [[nodiscard]] bool hasClipboardPaste() const { return m_hasClipboardFiles || m_hasClipboardImage; }
    [[nodiscard]] bool clipboardBannerVisible() const { return m_clipboardBannerVisible; }
    [[nodiscard]] bool clipboardIsCut() const { return m_clipboardIsCut; }
    [[nodiscard]] int clipboardCount() const { return m_clipboardCount; }
    [[nodiscard]] QString clipboardFirstName() const { return m_clipboardFirstName; }
    [[nodiscard]] int windowWidth() const { return m_windowWidth; }
    void setWindowWidth(int w);
    [[nodiscard]] int windowHeight() const { return m_windowHeight; }
    void setWindowHeight(int h);
    [[nodiscard]] QString defaultViewMode() const { return m_defaultViewMode; }
    void setDefaultViewMode(const QString& mode);
    [[nodiscard]] int defaultSortField() const { return m_defaultSortField; }
    void setDefaultSortField(int field);
    [[nodiscard]] int defaultSortOrder() const { return m_defaultSortOrder; }
    void setDefaultSortOrder(int order);
    [[nodiscard]] bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool v);
    [[nodiscard]] bool foldersFirst() const { return m_foldersFirst; }
    void setFoldersFirst(bool v);
    [[nodiscard]] QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& mode);
    [[nodiscard]] QString themeVariant() const { return m_themeVariant; }
    void setThemeVariant(const QString& variant);
    [[nodiscard]] QString themeContrast() const { return m_themeContrast; }
    void setThemeContrast(const QString& contrast);
    [[nodiscard]] bool useCaelestiaTheme() const { return m_useCaelestiaTheme; }
    void setUseCaelestiaTheme(bool enabled);
    [[nodiscard]] QString pickerWindowMode() const { return m_pickerWindowMode; }
    void setPickerWindowMode(const QString& mode);
    [[nodiscard]] bool saveSession() const { return m_saveSession; }
    void setSaveSession(bool v);
    Q_INVOKABLE void saveSessionState(const QVariantList& tabs, int activeIndex);
    Q_INVOKABLE QVariantMap loadSessionState() const;
    [[nodiscard]] bool transparencyEnabled() const;
    void setTransparencyEnabled(bool v);
    [[nodiscard]] int uiScale() const { return m_uiScale; }
    void setUiScale(int v);
    [[nodiscard]] QString fontStyle() const { return m_fontStyle; }
    void setFontStyle(const QString& v);
    [[nodiscard]] QString languageMode() const { return m_languageMode; }
    void setLanguageMode(const QString& mode);
    [[nodiscard]] bool smartViewEnabled() const { return m_smartViewEnabled; }
    void setSmartViewEnabled(bool v);
    [[nodiscard]] bool showFileExtensions() const { return m_showFileExtensions; }
    void setShowFileExtensions(bool v);
    [[nodiscard]] bool showFileTypeColumn() const { return m_showFileTypeColumn; }
    void setShowFileTypeColumn(bool v);
    [[nodiscard]] bool showWindowControls() const { return m_windowControlsMode == QLatin1String("full"); }
    void setShowWindowControls(bool v);
    [[nodiscard]] QString windowControlsMode() const { return m_windowControlsMode; }
    void setWindowControlsMode(const QString& mode);
    [[nodiscard]] QVariantMap bookmarkIcons() const { return m_bookmarkIcons; }
    Q_INVOKABLE QString bookmarkIcon(const QString& path) const;
    Q_INVOKABLE void setBookmarkIcon(const QString& path, const QString& iconName);
    [[nodiscard]] QString clipboardImagePasteMode() const { return m_clipboardImagePasteMode; }
    void setClipboardImagePasteMode(const QString& mode);
    [[nodiscard]] bool showItemBackground() const { return m_showItemBackground; }
    void setShowItemBackground(bool v);
    [[nodiscard]] bool animationsEnabled() const { return m_animationsEnabled; }
    void setAnimationsEnabled(bool v);
    [[nodiscard]] qreal animationSpeed() const { return m_animationSpeed; }
    void setAnimationSpeed(qreal speed);
    [[nodiscard]] bool showClipboardBanner() const { return m_showClipboardBanner; }
    void setShowClipboardBanner(bool v);
    [[nodiscard]] bool compactContextMenu() const { return m_compactContextMenu; }
    void setCompactContextMenu(bool v);
    [[nodiscard]] bool showPermanentDelete() const { return m_showPermanentDelete; }
    void setShowPermanentDelete(bool v);
    [[nodiscard]] QString appColorMode() const { return m_appColorMode; }
    void setAppColorMode(const QString& mode);
    [[nodiscard]] QString customAccentHex() const { return m_customAccentHex; }
    void setCustomAccentHex(const QString& hex);
    [[nodiscard]] bool resumeAudioAfterVideo() const { return m_resumeAudioAfterVideo; }
    void setResumeAudioAfterVideo(bool v);
    [[nodiscard]] double mediaVolume() const { return m_mediaVolume; }
    void setMediaVolume(double v);
    [[nodiscard]] QString windowMode() const { return m_windowMode; }
    void setWindowMode(const QString& mode);
    [[nodiscard]] QString audioPlayerView() const { return m_audioPlayerView; }
    void setAudioPlayerView(const QString& mode);
    [[nodiscard]] QString terminalApp() const { return m_terminalApp; }
    void setTerminalApp(const QString& app);
    [[nodiscard]] bool builtInTerminalEnabled() const { return m_builtInTerminalEnabled; }
    void setBuiltInTerminalEnabled(bool v);
    [[nodiscard]] bool showSidebarSettingsButton() const { return m_showSidebarSettingsButton; }
    void setShowSidebarSettingsButton(bool v);
    [[nodiscard]] QString sidebarSettingsPosition() const { return m_sidebarSettingsPosition; }
    void setSidebarSettingsPosition(const QString& pos);
    [[nodiscard]] QString sidebarMode() const { return m_sidebarMode; }
    void setSidebarMode(const QString& mode);
    [[nodiscard]] int sidebarWidth() const { return m_sidebarWidth; }
    void setSidebarWidth(int w);
    [[nodiscard]] bool showTabBar() const { return m_showTabBar; }
    void setShowTabBar(bool v);
    [[nodiscard]] bool autoHideTabBar() const { return m_autoHideTabBar; }
    void setAutoHideTabBar(bool v);
    [[nodiscard]] bool transferTabsOnClose() const { return m_transferTabsOnClose; }
    void setTransferTabsOnClose(bool v);
    [[nodiscard]] QString viewerOpenMode() const { return m_viewerOpenMode; }
    void setViewerOpenMode(const QString& mode);
    [[nodiscard]] bool pauseMediaOnTabSwitch() const { return m_pauseMediaOnTabSwitch; }
    void setPauseMediaOnTabSwitch(bool v);
    [[nodiscard]] bool allowSimultaneousAudio() const { return m_allowSimultaneousAudio; }
    void setAllowSimultaneousAudio(bool v);
    [[nodiscard]] bool showDuplicateAction() const { return m_showDuplicateAction; }
    void setShowDuplicateAction(bool v);
    [[nodiscard]] bool showCreateSymlinkAction() const { return m_showCreateSymlinkAction; }
    void setShowCreateSymlinkAction(bool v);
    [[nodiscard]] bool showSelectionBar() const { return m_showSelectionBar; }
    void setShowSelectionBar(bool v);
    [[nodiscard]] bool showNotificationsBar() const { return m_showNotificationsBar; }
    void setShowNotificationsBar(bool v);
    [[nodiscard]] bool showListColumnHeader() const { return m_showListColumnHeader; }
    void setShowListColumnHeader(bool v);
    [[nodiscard]] QString lastPickerOpenDir() const { return m_lastPickerOpenDir; }
    void setLastPickerOpenDir(const QString& dir);
    [[nodiscard]] QString lastPickerSaveDir() const { return m_lastPickerSaveDir; }
    void setLastPickerSaveDir(const QString& dir);
    [[nodiscard]] bool hasPkexec() const;
    [[nodiscard]] bool ignoreDefaultViewerInExplorer() const { return m_ignoreDefaultViewerInExplorer; }
    void setIgnoreDefaultViewerInExplorer(bool v);
    [[nodiscard]] qreal scrollSpeed() const { return m_scrollSpeed; }
    void setScrollSpeed(qreal v);
    [[nodiscard]] QString performanceProfile() const { return m_performanceProfile; }
    void setPerformanceProfile(const QString& profile);
    [[nodiscard]] int componentUnloadDelayMs() const;

    [[nodiscard]] QString folderViewMode() const { return m_folderViewMode; }
    void setFolderViewMode(const QString& mode);
    [[nodiscard]] QVariantMap folderPrefs() const { return m_pinnedFolderPrefs; }
    Q_INVOKABLE bool hasFolderPref(const QString& path, bool perFolderScope = false) const;
    Q_INVOKABLE QVariantMap folderPref(const QString& path, bool perFolderScope = false) const;
    Q_INVOKABLE void setFolderPref(const QString& path, const QVariantMap& pref, bool perFolderScope = false);
    Q_INVOKABLE void removeFolderPref(const QString& path, bool perFolderScope = false);

    [[nodiscard]] QVariantList listColumnsConfig() const;
    Q_INVOKABLE void moveListColumn(int from, int to);
    Q_INVOKABLE void setListColumnEnabled(int index, bool enabled);

    [[nodiscard]] bool treeViewEnabled() const { return m_treeViewEnabled; }
    void setTreeViewEnabled(bool v);
    [[nodiscard]] bool singleClickOpen() const { return m_singleClickOpen; }
    void setSingleClickOpen(bool v);
    [[nodiscard]] int gridScale() const { return m_gridScale; }
    void setGridScale(int v);
    [[nodiscard]] int listScale() const { return m_listScale; }
    void setListScale(int v);
    [[nodiscard]] bool showMediaBadges() const { return m_showMediaBadges; }
    void setShowMediaBadges(bool v);
    [[nodiscard]] bool showThumbnails() const { return m_showThumbnails; }
    void setShowThumbnails(bool v);
    [[nodiscard]] QVariantMap shortcuts() const;
    Q_INVOKABLE QVariantList shortcutDefinitions() const;
    Q_INVOKABLE QString shortcutFor(const QString& actionId) const;
    Q_INVOKABLE void setShortcut(const QString& actionId, const QString& sequence);
    Q_INVOKABLE void resetShortcut(const QString& actionId);
    Q_INVOKABLE void resetAllShortcuts();
    [[nodiscard]] bool nativeTilingWm() const;
    Q_INVOKABLE QVariantMap systemInfo() const;

    [[nodiscard]] QVariantList sidebarPlacesConfig() const;
    Q_INVOKABLE void moveSidebarPlace(int from, int to);
    Q_INVOKABLE void moveSidebarPlaceById(const QString& fromId, const QString& toId);
    Q_INVOKABLE void setSidebarPlaceEnabled(int index, bool enabled);
    Q_INVOKABLE void removeSidebarPlace(int index);
    Q_INVOKABLE void addSidebarPlace(const QString& id);
    Q_INVOKABLE QVariantList availableSidebarPlaces() const;

    [[nodiscard]] QString driveSpaceMode() const { return m_driveSpaceMode; }
    void setDriveSpaceMode(const QString& mode);
    [[nodiscard]] QStringList disabledDriveIds() const { return m_disabledDriveIds; }
    [[nodiscard]] QStringList removedDriveIds() const { return m_removedDriveIds; }
    [[nodiscard]] QStringList revealedDriveIds() const { return m_revealedDriveIds; }
    [[nodiscard]] QStringList driveOrder() const { return m_driveOrder; }
    Q_INVOKABLE void setDriveEnabled(const QString& driveId, bool enabled);
    Q_INVOKABLE void removeSidebarDrive(const QString& driveId);
    Q_INVOKABLE void addSidebarDrive(const QString& driveId, bool wasAutoHidden);
    Q_INVOKABLE void reorderSidebarDrives(const QStringList& visibleOrderedIds, int fromIndex, int toIndex);

    Q_INVOKABLE QString mimeDefaultOverride(const QString& mimeType) const;
    Q_INVOKABLE void setMimeDefaultOverride(const QString& mimeType, const QString& handlerId);

    [[nodiscard]] bool isDefaultFileManager() const { return m_isDefaultFileManager; }
    Q_INVOKABLE bool setAsDefaultFileManager();
    Q_INVOKABLE void refreshDefaultFileManagerStatus();
    [[nodiscard]] bool isDefaultMediaViewer() const { return m_isDefaultMediaViewer; }
    Q_INVOKABLE bool setAsDefaultMediaViewer();
    Q_INVOKABLE void refreshDefaultMediaViewerStatus();
    [[nodiscard]] bool isNestIconThemeActive() const { return m_isNestIconThemeActive; }
    [[nodiscard]] QString iconThemeScope() const { return m_iconThemeScope; }
    void setIconThemeScope(const QString& scope);
    [[nodiscard]] int iconThemeRevision() const { return m_iconThemeRevision; }
    Q_INVOKABLE bool applyNestIconTheme();
    Q_INVOKABLE bool applyNestIconThemeScope(const QString& scope);
    Q_INVOKABLE void refreshIconThemeStatus();
    Q_INVOKABLE void syncDesktopMimeAssociations();
    Q_INVOKABLE bool openUrlExternal(const QString& url) const;

    Q_INVOKABLE QVariantMap readTextFile(const QString& path) const;
    Q_INVOKABLE QVariantMap writeTextFile(const QString& path, const QString& content) const;
    Q_INVOKABLE QString parentDir(const QString& path) const;
    Q_INVOKABLE QVariantMap inspectAddressTarget(const QString& rawPath) const;
    Q_INVOKABLE QSize cappedImageSourceSize(const QString& path, int maxDim) const;
    Q_INVOKABLE void applyWindowBlur(QWindow* window, bool enabled, int cornerRadius) const;

    Q_INVOKABLE void copyToClipboard(const QStringList& paths, bool isCut);
    Q_INVOKABLE void pasteFromClipboard(const QString& destDir, nest::core::FileOpsManager* ops);
    Q_INVOKABLE void pasteAsSymlinksFromClipboard(const QString& destDir, nest::core::FileOpsManager* ops);
    Q_INVOKABLE bool savePendingClipboardImage(const QString& destDir, const QString& fileName);
    Q_INVOKABLE void transferOrExtractPaths(const QStringList& paths, const QString& destDir,
        nest::core::FileOpsManager* ops, bool copyMode);
    Q_INVOKABLE QStringList extractDropPaths(const QList<QUrl>& urls, const QString& archiveMimeText) const;
    Q_INVOKABLE void clearClipboard();
    Q_INVOKABLE void refreshClipboard();
    Q_INVOKABLE void copyTextToClipboard(const QString& text, const QString& toastOverride = QString());
    Q_INVOKABLE void openDetachedMedia(const QString& path, int positionMs = 0, bool muted = false);
    Q_INVOKABLE bool isPathCut(const QString& path) const;
    Q_INVOKABLE QList<QUrl> pathsToUrls(const QStringList& paths) const;
    Q_INVOKABLE QStringList urlsToLocalPaths(const QList<QUrl>& urls) const;
    Q_INVOKABLE void startExternalDrag(QObject* source, const QStringList& paths);
    Q_INVOKABLE QVariantMap readAudioMeta(const QString& path) const;
    Q_INVOKABLE QVariantMap layoutGridFileName(
        const QString& baseName, const QString& extension, const QFont& font, qreal maxWidth, int maxLines = 2) const;
    Q_INVOKABLE QString homePath() const;
    Q_INVOKABLE bool fileExists(const QString& path) const;
    Q_INVOKABLE QVariantList availableTerminals() const;
    Q_INVOKABLE QString autoDetectedTerminalName() const;

    // Archive & disk image helpers
    Q_INVOKABLE static bool isArchiveFile(const QString& path);
    Q_INVOKABLE static bool isDiskImageFile(const QString& path);
    Q_INVOKABLE void mountDiskImage(const QString& path);
    Q_INVOKABLE void trimMemory();
    void setQmlEngine(QQmlEngine* engine);
    Q_INVOKABLE static bool isArchiveUri(const QString& uri);
    Q_INVOKABLE QVariantList archiveFormats() const;
    Q_INVOKABLE QString archiveFormatExtension(const QString& formatId) const;
    Q_INVOKABLE QString makeArchiveUri(const QString& archivePath, const QString& innerPath = QString()) const;
    Q_INVOKABLE QVariantMap parseArchiveUri(const QString& uri) const;
    Q_INVOKABLE QString archiveStemName(const QString& archivePath) const;
    Q_INVOKABLE QVariantMap extractArchiveEntryToTemp(const QString& archivePath, const QString& innerPath) const;
    Q_INVOKABLE void setArchivePassword(const QString& archivePath, const QString& password) const;
    Q_INVOKABLE bool archiveNeedsHeaderPassword(const QString& archivePath) const;
    Q_INVOKABLE bool unlockArchiveHeader(const QString& archivePath, const QString& password) const;
    Q_INVOKABLE bool archiveNeedsExtractPassword(const QString& archivePath) const;
    Q_INVOKABLE bool unlockArchiveForExtract(const QString& archivePath, const QString& password) const;
    Q_INVOKABLE void launchExtractPicker(const QString& archivePath, const QString& innerSubPath = QString());

    void setSettingsFileOverride(const QString& filePath);
    void setMimeAppsListOverride(const QString& filePath);

signals:
    void clipboardChanged();
    void settingsChanged();
    void mediaVolumeChanged();
    void gridScaleChanged();
    void listScaleChanged();
    void folderPrefsChanged();
    void bookmarkIconsChanged();
    void listColumnsConfigChanged();
    void sidebarPlacesConfigChanged();
    void sidebarDrivesConfigChanged();
    void defaultFileManagerChanged();
    void defaultMediaViewerChanged();
    void iconThemeChanged();
    void shortcutsChanged();
    void windowRoleChanged();
    void openPathsRequested(const QStringList& paths);
    void openPathsForWindowRequested(const QString& targetInstanceId, const QStringList& paths);
    void mergeTabsRequested(const QVariantList& tabs);
    void mergeTabsForWindowRequested(const QString& targetInstanceId, const QVariantList& tabs);
    void audioTransferRequested(const QVariantMap& state);
    void audioTransferForWindowRequested(const QString& targetInstanceId, const QVariantMap& state);
    void handoffCompleteRequested(const QString& kind);
    void handoffCompleteForWindowRequested(const QString& targetInstanceId, const QString& kind);
    void pauseMusicRequested();
    void pauseMusicForOtherWindowsRequested(const QString& callerInstanceId);
    void resumeMusicRequested();
    void resumeMusicForOtherWindowsRequested(const QString& callerInstanceId);
    void pauseMediaRequested();
    void pauseMediaForOtherWindowsRequested(const QString& callerInstanceId);
    void spawnWindowRequested(const QJsonObject& config, QLocalSocket* replySocket);
    void standaloneOpenRequested(const QString& kind, const QString& path, const QVariantMap& extra);
    void extractPickerFinished(const QString& archivePath, const QString& destDir, const QString& innerSubPath);
    void clipboardImageNameRequested(const QString& destDir, const QString& suggestedName);
    void clipboardImageSaved(const QString& destDir, const QString& savedPath);
    void diskImageMounted(const QString& mountPoint);
    void errorMessage(const QString& message);
    void toastMessage(const QString& message);

private:
    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    void resetSidebarPlacesToDefault();
    void loadSettings();
    void saveSettings() const;
    void refreshClipboardState();
    void writeInstanceRegistration() const;

    struct LiveInstanceInfo {
        QString id;
        qint64 pid = 0;
        QString socket;
        QString role;
        QString subRole;
        int ipcVersion = 1;
    };

    static QString instanceRegistryDir();
    static QList<LiveInstanceInfo> liveInstances(const QString& excludeId = QString());
    static QList<LiveInstanceInfo> liveExplorerInstances(const QString& excludeId = QString());
    QString settingsFilePath() const;
    QString mimeAppsListPath() const;

    struct ManagedWindowEntry {
        QPointer<QObject> window;
        QPointer<QObject> config;
        qint64 lastActivatedMs = 0;
    };

    void syncAggregateInstanceRole();
    void removeManagedWindow(QObject* window);
    void updateSettingsWatcher();
    void updateMimeWatchers();
    void applyAnimationSpeedState();
    void applyPerformanceProfile();
    void performTrimMemory();
    QString preferredExplorerInstanceId(const QString& excludeInstanceId = QString()) const;
    bool writeDesktopAndPortalIntegration();
    bool applyMimeDefaultsToList(const QStringList& mimes, const QString& desktopId);

    QLocalServer* m_ipcServer = nullptr;
    QString m_ipcSocketName;
    QList<ManagedWindowEntry> m_managedWindows;
    QString m_windowInstanceId;
    QString m_windowRole = QStringLiteral("explorer");
    QString m_windowSubRole;
    QString m_settingsFileOverride;
    QString m_mimeAppsListOverride;
    QFileSystemWatcher* m_settingsWatcher = nullptr;
    QFileSystemWatcher* m_mimeWatcher = nullptr;
    mutable qint64 m_lastSelfSaveMs = 0;
    bool m_isDefaultFileManager = false;
    bool m_isDefaultMediaViewer = false;
    bool m_isNestIconThemeActive = false;
    QString m_iconThemeScope = QStringLiteral("none");
    qint64 m_lastIconReapplyMs = 0;
    int m_iconThemeRevision = 1;
    QFileSystemWatcher* m_iconConfigWatcher = nullptr;
    bool m_hasClipboardFiles = false;
    bool m_hasClipboardImage = false;
    bool m_clipboardBannerVisible = false;
    bool m_clipboardIsCut = false;
    int m_clipboardCount = 0;
    QString m_clipboardFirstName;
    QString m_lastDismissedClipSig;
    QSet<QString> m_cutPaths;
    QByteArray m_pendingImageBytes;
    QString m_pendingImageExt;
    QString m_startupViewMode;
    QString m_startupMediaPath;
    int m_startupMediaPosMs = 0;
    bool m_startupMediaMuted = false;
    QString m_startupAudioPath;
    bool m_startupAudioStandalone = false;
    QString m_startupTextPath;
    QVariantMap m_startupTabState;

    QString m_pickerMode;
    bool m_pickerMultiple = false;
    bool m_pickerDirectory = false;
    bool m_pickerExtractMode = false;
    QString m_pickerSuggestedName;
    QString m_pickerTitle;
    QString m_pickerAcceptLabel;
    QVariantList m_pickerFilters;
    int m_pickerInitialFilterIndex = 0;
    QString m_pickerParentWindow;
    QString m_pickerResultFile;

    int m_windowWidth = 1060;
    int m_windowHeight = 660;
    QString m_defaultViewMode = QStringLiteral("grid");
    int m_defaultSortField = 0;
    int m_defaultSortOrder = 0;
    bool m_showHidden = false;
    bool m_foldersFirst = true;
    QString m_themeMode = QStringLiteral("system");
    QString m_themeVariant = QStringLiteral("tonalspot");
    QString m_themeContrast = QStringLiteral("standard");
    bool m_useCaelestiaTheme = false;
    bool m_hasThemeVariantSetting = false;
    QString m_pickerWindowMode = QStringLiteral("floating");
    bool m_saveSession = false;
    QVariantList m_sessionTabs;
    int m_sessionActiveIndex = 0;
    int m_sidebarSchema = 2;
    bool m_hasTransparencyOverride = false;
    bool m_transparencyEnabled = false;
    int m_uiScale = 100;
    QString m_fontStyle = QStringLiteral("default");
    QString m_languageMode = QStringLiteral("system");
    bool m_smartViewEnabled = true;
    bool m_showFileExtensions = true;
    bool m_showFileTypeColumn = false;
    QString m_windowControlsMode = QStringLiteral("full");
    QVariantMap m_bookmarkIcons;
    QString m_clipboardImagePasteMode = QStringLiteral("auto");
    bool m_showItemBackground = true;
    bool m_animationsEnabled = true;
    qreal m_animationSpeed = 1.0;
    bool m_showClipboardBanner = true;
    bool m_compactContextMenu = false;
    bool m_showPermanentDelete = false;
    QString m_appColorMode = QStringLiteral("system");
    QString m_customAccentHex = QStringLiteral("#4285f4");
    bool m_resumeAudioAfterVideo = false;
    double m_mediaVolume = 1.0;
    QString m_windowMode = QStringLiteral("balanced");
    QString m_audioPlayerView = QStringLiteral("full");
    QString m_terminalApp = QStringLiteral("auto");
    bool m_builtInTerminalEnabled = false;
    bool m_showSidebarSettingsButton = true;
    QString m_sidebarSettingsPosition = QStringLiteral("bottom");
    QString m_sidebarMode = QStringLiteral("fixed");
    int m_sidebarWidth = 245;
    bool m_showTabBar = true;
    bool m_autoHideTabBar = true;
    bool m_transferTabsOnClose = false;
    QString m_viewerOpenMode = QStringLiteral("current_tab");
    bool m_pauseMediaOnTabSwitch = false;
    bool m_allowSimultaneousAudio = true;
    bool m_showDuplicateAction = false;
    bool m_showCreateSymlinkAction = true;
    bool m_showSelectionBar = true;
    bool m_showNotificationsBar = true;
    bool m_showListColumnHeader = true;
    QString m_lastPickerOpenDir;
    QString m_lastPickerSaveDir;
    bool m_ignoreDefaultViewerInExplorer = false;
    qreal m_scrollSpeed = 1.0;
    QString m_performanceProfile = QStringLiteral("normal");
    QString m_folderViewMode = QStringLiteral("global");
    QVariantMap m_pinnedFolderPrefs;
    QVariantMap m_perFolderPrefs;
    struct ListColumnConfig {
        QString id;
        bool enabled = true;
    };
    QList<ListColumnConfig> m_listColumns;
    bool m_treeViewEnabled = false;
    bool m_singleClickOpen = false;
    int m_gridScale = 100;
    int m_listScale = 100;
    bool m_showMediaBadges = true;
    bool m_showThumbnails = true;
    QHash<QString, QString> m_shortcutOverrides;
    QList<SidebarPlaceConfig> m_sidebarPlaces;
    QString m_driveSpaceMode = QStringLiteral("used");
    QStringList m_disabledDriveIds;
    QStringList m_removedDriveIds;
    QStringList m_revealedDriveIds;
    QStringList m_driveOrder;
    QHash<QString, QString> m_mimeDefaults;
    QStringList m_startupPaths;
    QStringList m_startupRevealPaths;
    QStringList m_startupPropertiesPaths;
    QPointer<QQmlEngine> m_qmlEngine;
    QTimer m_trimTimer;
    QTimer m_deferredSaveTimer;
};

} // namespace nest::core
