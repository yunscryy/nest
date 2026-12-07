#pragma once

#include <qhash.h>
#include <qimage.h>
#include <qjsonobject.h>
#include <qmutex.h>
#include <qobject.h>
#include <qpluginloader.h>
#include <qqmlintegration.h>
#include <qquickimageprovider.h>
#include <qset.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qvariant.h>

#include "pluginprocess.hpp"

class QQmlEngine;
class QJSEngine;

namespace nest::plugin {
class NestPluginInterface;
}

namespace nest::core {

class PluginManager;

class PluginHostContext : public QObject {
    Q_OBJECT

public:
    explicit PluginHostContext(PluginManager* mgr, QString pluginId, QString pluginDir, QObject* parent = nullptr);

    Q_INVOKABLE QVariant getSetting(const QString& key, const QVariant& defaultValue = QVariant()) const;
    Q_INVOKABLE void setSetting(const QString& key, const QVariant& value);
    Q_INVOKABLE QString tr(const QString& key, const QString& fallback = QString()) const;
    Q_INVOKABLE bool isLightTheme() const;
    Q_INVOKABLE QVariantMap paletteColors() const;
    Q_INVOKABLE QString pluginId() const { return m_pluginId; }
    Q_INVOKABLE QString pluginDir() const { return m_pluginDir; }
    Q_INVOKABLE QString configDir() const;
    Q_INVOKABLE QString dataDir() const;
    Q_INVOKABLE void emitPluginEvent(const QString& eventName, const QVariantMap& payload = {});

signals:
    void themeChanged();
    void settingChanged(const QString& key, const QVariant& value);
    void languageChanged();

private:
    PluginManager* m_mgr = nullptr;
    QString m_pluginId;
    QString m_pluginDir;
};

class PluginIconProvider : public QQuickImageProvider {
public:
    PluginIconProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

class PluginManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool initialized READ initialized NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList toolbarMenuItems READ toolbarMenuItems NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList bottomPanels READ bottomPanels NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantList shortcuts READ shortcuts NOTIFY pluginsChanged)
    Q_PROPERTY(bool hasTerminalProvider READ hasTerminalProvider NOTIFY pluginsChanged)
    Q_PROPERTY(QVariantMap terminalProviderInfo READ terminalProviderInfo NOTIFY pluginsChanged)
    Q_PROPERTY(QString userPluginsDir READ userPluginsDir CONSTANT)

public:
    static PluginManager* instance();
    static PluginManager* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    void initialize(QQmlEngine* engine);
    [[nodiscard]] bool initialized() const { return m_initialized; }

    void setPluginDirsOverride(const QStringList& dirs);
    void setConfigDirOverride(const QString& dir);
    void setSkipDesktopSync(bool skip) { m_skipDesktopSync = skip; }

    [[nodiscard]] QString userPluginsDir() const;
    [[nodiscard]] QString pluginDirForId(const QString& pluginId) const;
    [[nodiscard]] QString pluginConfigPath(const QString& pluginId) const;
    [[nodiscard]] QString pluginDataPath(const QString& pluginId) const;

    [[nodiscard]] QVariantList plugins() const;
    [[nodiscard]] QVariantList toolbarMenuItems() const;
    [[nodiscard]] QVariantList bottomPanels() const;
    [[nodiscard]] QVariantList shortcuts() const;
    [[nodiscard]] bool hasTerminalProvider() const;
    [[nodiscard]] QVariantMap terminalProviderInfo() const;

    Q_INVOKABLE QVariantList contextMenuItems(const QString& menuId, const QVariantMap& context) const;
    Q_INVOKABLE QVariantMap matchViewerForPath(const QString& filePath, bool overrideOnly = false) const;
    Q_INVOKABLE QVariantMap viewerInfoByKey(const QString& viewerKey) const;
    Q_INVOKABLE QVariantList viewersForPath(const QString& filePath) const;
    [[nodiscard]] QStringList allPluginViewerMimeTypes() const;
    Q_INVOKABLE QVariantMap pageInfo(const QString& uri) const;
    Q_INVOKABLE QString resolvedTerminalMode() const;

    // Lightweight pre-GUI manifest check for CLI / IPC fast-path
    static QVariantMap matchViewerManifestOnly(const QString& filePath,
        const QStringList& overrideDirs = {}, const QString& overrideConfigDir = QString());

    // Per-plugin settings
    Q_INVOKABLE QVariant getSetting(const QString& pluginId, const QString& key,
        const QVariant& defaultValue = QVariant()) const;
    Q_INVOKABLE void setSetting(const QString& pluginId, const QString& key, const QVariant& value);
    Q_INVOKABLE QVariantMap allSettings(const QString& pluginId) const;
    Q_INVOKABLE void resetSettings(const QString& pluginId);

    // Per-plugin i18n
    Q_INVOKABLE QString pluginTr(const QString& pluginId, const QString& key,
        const QString& fallback = QString()) const;
    Q_INVOKABLE QString pluginArg1(const QString& pluginId, const QString& key, const QString& a1) const;
    Q_INVOKABLE QString pluginArg2(const QString& pluginId, const QString& key,
        const QString& a1, const QString& a2) const;

    // Process bridge & event bus
    Q_INVOKABLE int runProcess(const QString& pluginId, const QString& program, const QStringList& args = {},
        const QString& workingDir = QString(), const QVariantMap& env = {});
    Q_INVOKABLE bool cancelProcess(int requestId);
    Q_INVOKABLE void emitHostEvent(const QString& eventName, const QVariantMap& payload = {});

    // Native C++ plugin object factory & background hooks (thread-safe)
    Q_INVOKABLE QObject* createNativeObject(const QString& pluginId, const QString& typeName, QObject* parent = nullptr);
    [[nodiscard]] bool hasThumbnailerFor(const QString& mimeType, const QString& suffix) const;
    [[nodiscard]] QImage generateThumbnail(const QString& path, const QString& mimeType, int targetPx) const;
    [[nodiscard]] QVariantList extractMetadata(const QString& path, const QString& mimeType) const;
    [[nodiscard]] bool handlesVfsScheme(const QString& scheme) const;
    [[nodiscard]] QVariantList listVirtualDirectory(const QString& uri, QString* errorOut = nullptr) const;

    // Management actions
    Q_INVOKABLE void setPluginEnabled(const QString& pluginId, bool enabled);
    Q_INVOKABLE QVariantMap inspectPluginArchive(const QString& archivePath) const;
    Q_INVOKABLE QVariantMap installPluginArchive(const QString& archivePath);
    Q_INVOKABLE void openInstallPluginPicker();
    Q_INVOKABLE bool uninstallPlugin(const QString& pluginId);
    Q_INVOKABLE void openPluginsFolder();
    Q_INVOKABLE void reloadPlugins();
    Q_INVOKABLE void reportPluginError(const QString& pluginId, const QString& errorMessage);
    Q_INVOKABLE QString resolvePluginUrl(const QString& pluginId, const QString& relativePath) const;

    // Desktop app integration (works even when plugin library is not loaded/enabled)
    Q_INVOKABLE bool isDesktopAppInstalled(const QString& pluginId) const;
    Q_INVOKABLE bool installDesktopApp(const QString& pluginId);
    Q_INVOKABLE bool uninstallDesktopApp(const QString& pluginId);

signals:
    void pluginsChanged();
    void pluginSettingChanged(const QString& pluginId, const QString& key, const QVariant& value);
    void pluginErrorReported(const QString& pluginId, const QString& message);
    void pluginArchivePicked(const QString& archivePath, const QVariantMap& info);
    void pluginInstallFinished(bool ok, const QString& message);
    void desktopAppChanged(const QString& pluginId);
    void hostEvent(const QString& eventName, const QVariantMap& payload);
    void processOutput(int requestId, const QString& pluginId, const QString& stdOut, const QString& stdErr);
    void processFinished(int requestId, const QString& pluginId, int exitCode, const QString& stdOut,
        const QString& stdErr, const QString& errorString);

private:
    struct ViewerDef {
        QString pluginId;
        QString viewerId;
        QString key; // pluginId:viewerId
        QString nameRaw;
        QString descRaw;
        QString icon;
        QStringList extensions;
        QStringList mimeTypes;
        int priority = 0;
        bool overrideBuiltin = false;
        QString qml;
        QString dockQml;
    };

    struct PageDef {
        QString pluginId;
        QString pageId;
        QString nameRaw;
        QString icon;
        QString qml;
        QString dockQml;
        bool showNavBar = false;
        bool showTabBar = true;
        bool showSidebar = true;
        QString surfaceMode = QStringLiteral("tab");
    };

    struct BottomPanelDef {
        QString pluginId;
        QString panelId;
        QString qml;
        QString position = QStringLiteral("aboveMusic");
        bool fullscreenVisible = false;
    };

    struct ExternalToolDef {
        QString pluginId;
        QString id;
        QStringList extensions;
        QStringList mimeTypes;
        QString command;
        QStringList args;
        bool native = false;
        QString scheme;
        QString nameRaw;
        QString icon;
    };

    struct PluginRecord {
        QString id;
        QString dir;
        bool isUserInstalled = false;
        bool builtin = false;
        int apiVersion = 0;
        QString nameRaw;
        QString descRaw;
        QString version;
        QString author;
        QString icon;
        bool defaultEnabled = true;
        bool enabled = false;
        bool hasError = false;
        QString errorString;
        QString defaultLanguage = QStringLiteral("en");
        QString i18nDir = QStringLiteral("i18n");
        QStringList permissions;
        QString library;
        QString qmlNamespace;
        QString settingsPage;
        QVariantList settingsSchema;
        QJsonObject desktopApp;
        QJsonObject contributes;

        QList<ViewerDef> viewers;
        QList<PageDef> pages;
        QList<BottomPanelDef> bottomPanels;
        QList<ExternalToolDef> thumbnailers;
        QList<ExternalToolDef> metadataProviders;
        QList<ExternalToolDef> vfsProviders;
        bool hasTerminalProvider = false;
        QString terminalPageId;
        QString terminalModeKey;

        QPluginLoader* loader = nullptr;
        nest::plugin::NestPluginInterface* native = nullptr;
        PluginHostContext* hostContext = nullptr;
        mutable QHash<QString, QHash<QString, QString>> i18nCache;
    };

    explicit PluginManager(QObject* parent = nullptr);
    ~PluginManager() override;

    QStringList discoveryDirs() const;
    QString configRootDir() const;
    QString pluginsStateFilePath() const;
    void loadPluginsState();
    void savePluginsState() const;
    void scanAndLoadAll();
    void unloadAllNativePlugins();
    void loadNativePlugin(PluginRecord& rec);
    void unloadNativePlugin(PluginRecord& rec);
    void applyDynamicContributes();
    void rebuildLookups();
    QString resolveText(const QString& pluginId, const QString& rawOrKey, const QString& fallback = QString()) const;
    QString resolveIconSource(const QString& pluginId, const QString& iconVal) const;
    QString resolveIconName(const QString& iconVal) const;
    void ensureI18nCatalog(const PluginRecord& rec, const QString& lang) const;
    QVariantMap loadPluginSettingsFile(const QString& pluginId) const;
    void savePluginSettingsFile(const QString& pluginId, const QVariantMap& data) const;
    static bool matchesWhenClause(const QVariantMap& when, const QVariantMap& ctx);
    static bool matchesExtensionsOrMimes(const QStringList& exts, const QStringList& mimes,
        const QString& path, const QString& mimeName, const QString& suffix);
    static QString sanitizeSubPath(const QString& relPath);

    QQmlEngine* m_engine = nullptr;
    bool m_initialized = false;
    bool m_skipDesktopSync = false;
    QStringList m_pluginDirsOverride;
    QString m_configDirOverride;
    PluginProcessManager m_processMgr;

    mutable QRecursiveMutex m_mutex;
    QHash<QString, bool> m_enabledOverrides;
    QList<PluginRecord> m_plugins;
    QHash<QString, int> m_pluginIndexById;
    QHash<QString, QVariantMap> m_settingsCache;
    QString m_lastSyncedMimeSig;
};

} // namespace nest::core
