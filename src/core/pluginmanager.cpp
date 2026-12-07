#include "pluginmanager.hpp"

#include <qcoreapplication.h>
#include <qdesktopservices.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qimagereader.h>
#include <qjsengine.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qmetaobject.h>
#include <qmimedatabase.h>
#include <qpainter.h>
#include <qprocess.h>
#include <qqmlengine.h>
#include <qregularexpression.h>
#include <qsavefile.h>
#include <qstandardpaths.h>
#include <qsvgrenderer.h>
#include <qtemporarydir.h>
#include <qurl.h>
#include <quuid.h>

#include <algorithm>
#include <atomic>

#include "appcontroller.hpp"
#include "archivehelper.hpp"
#include "i18n.hpp"
#include "plugin_interface.hpp"
#include "theme/colours.hpp"

namespace nest::core {

static void ensurePluginManagerOnMainThread() {
    PluginManager::instance();
}
Q_COREAPP_STARTUP_FUNCTION(ensurePluginManagerOnMainThread)

namespace {

bool isValidPluginId(const QString& id) {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{1,95}$"));
    return re.match(id).hasMatch() && !id.contains(QLatin1String(".."));
}

QStringList jsonStringList(const QJsonValue& val) {
    QStringList out;
    if (!val.isArray())
        return out;
    const QJsonArray arr = val.toArray();
    out.reserve(arr.size());
    for (const QJsonValue& v : arr) {
        const QString s = v.toString().trimmed();
        if (!s.isEmpty())
            out.append(s);
    }
    return out;
}

QStringList defaultDiscoveryDirs() {
    QStringList dirs;
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    dirs.append(dataHome + QStringLiteral("/nest/plugins"));

    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty())
        dirs.append(appDir + QStringLiteral("/plugins"));

    dirs.append(QStringLiteral("/usr/local/share/nest/plugins"));
    dirs.append(QStringLiteral("/usr/share/nest/plugins"));
    dirs.removeDuplicates();
    return dirs;
}

QString defaultConfigRootDir() {
    QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfg.isEmpty())
        cfg = QDir::homePath() + QStringLiteral("/.config");
    return cfg + QStringLiteral("/nest");
}

QHash<QString, QColor> parseColorRoleMap(const QJsonObject& obj) {
    QHash<QString, QColor> out;
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        QString key = it.key().trimmed();
        if (key.startsWith(QLatin1String("m3")))
            key = key.mid(2);
        QString raw = it.value().toString().trimmed();
        if (raw.isEmpty())
            continue;
        if (!raw.startsWith(QLatin1Char('#')))
            raw.prepend(QLatin1Char('#'));
        const QColor c(raw);
        if (c.isValid())
            out.insert(key, c);
    }
    return out;
}

bool matchExtAndMime(const QStringList& exts, const QStringList& mimes, const QString& suffix,
    const QString& mimeName, const QStringList& ancestors) {
    if (!suffix.isEmpty() && exts.contains(suffix))
        return true;
    if (!mimeName.isEmpty()) {
        if (mimes.contains(mimeName))
            return true;
        for (const QString& anc : ancestors) {
            if (mimes.contains(anc))
                return true;
        }
    }
    return false;
}

QString resolveFileRef(const QString& baseDir, const QString& subPath) {
    if (subPath.isEmpty())
        return {};
    const QString cleanBase = QDir(baseDir).canonicalPath();
    if (cleanBase.isEmpty())
        return {};
    const QString candidate = QDir(cleanBase).filePath(subPath);
    const QFileInfo fi(candidate);
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty())
        return {};
    if (!canon.startsWith(cleanBase + QLatin1Char('/')) && canon != cleanBase)
        return {};
    return canon;
}

} // namespace

// ---------------------------------------------------------------------------
// PluginHostContext
// ---------------------------------------------------------------------------

PluginHostContext::PluginHostContext(PluginManager* mgr, QString pluginId, QString pluginDir, QObject* parent)
    : QObject(parent)
    , m_mgr(mgr)
    , m_pluginId(std::move(pluginId))
    , m_pluginDir(std::move(pluginDir)) {
    connect(nest::theme::Colours::instance(), &nest::theme::Colours::schemeReloaded,
        this, &PluginHostContext::themeChanged);
    connect(I18n::instance(), &I18n::languageChanged,
        this, &PluginHostContext::languageChanged);
    if (m_mgr) {
        connect(m_mgr, &PluginManager::pluginSettingChanged, this,
            [this](const QString& pid, const QString& key, const QVariant& val) {
                if (pid == m_pluginId)
                    emit settingChanged(key, val);
            });
    }
}

QVariant PluginHostContext::getSetting(const QString& key, const QVariant& defaultValue) const {
    return m_mgr ? m_mgr->getSetting(m_pluginId, key, defaultValue) : defaultValue;
}

void PluginHostContext::setSetting(const QString& key, const QVariant& value) {
    if (m_mgr)
        m_mgr->setSetting(m_pluginId, key, value);
}

QString PluginHostContext::tr(const QString& key, const QString& fallback) const {
    return m_mgr ? m_mgr->pluginTr(m_pluginId, key, fallback) : key;
}

bool PluginHostContext::isLightTheme() const {
    return nest::theme::Colours::instance()->light();
}

QVariantMap PluginHostContext::paletteColors() const {
    QVariantMap out;
    auto* pal = nest::theme::Colours::instance()->palette();
    const QMetaObject* meta = pal->metaObject();
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        const QMetaProperty prop = meta->property(i);
        const QColor c = prop.read(pal).value<QColor>();
        if (c.isValid())
            out.insert(QString::fromLatin1(prop.name()), c.name(QColor::HexArgb));
    }
    return out;
}

QString PluginHostContext::configDir() const {
    return m_mgr ? QFileInfo(m_mgr->pluginConfigPath(m_pluginId)).absolutePath() : QString();
}

QString PluginHostContext::dataDir() const {
    return m_mgr ? m_mgr->pluginDataPath(m_pluginId) : QString();
}

void PluginHostContext::emitPluginEvent(const QString& eventName, const QVariantMap& payload) {
    if (m_mgr)
        m_mgr->emitHostEvent(m_pluginId + QLatin1Char(':') + eventName, payload);
}

// ---------------------------------------------------------------------------
// PluginIconProvider
// ---------------------------------------------------------------------------

PluginIconProvider::PluginIconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage PluginIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const QString decoded = QUrl::fromPercentEncoding(id.toUtf8());
    const int slash = decoded.indexOf(QLatin1Char('/'));
    if (slash <= 0)
        return {};

    const QString pluginId = decoded.left(slash);
    const QString relPath = decoded.mid(slash + 1);
    const QString pluginDir = PluginManager::instance()->pluginDirForId(pluginId);
    if (pluginDir.isEmpty())
        return {};

    const QString absPath = resolveFileRef(pluginDir, relPath);
    if (absPath.isEmpty() || !QFileInfo::exists(absPath))
        return {};

    const int w = requestedSize.width() > 0 ? requestedSize.width() : 64;
    const int h = requestedSize.height() > 0 ? requestedSize.height() : 64;

    QImage img;
    if (absPath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) ||
        absPath.endsWith(QLatin1String(".svgz"), Qt::CaseInsensitive)) {
        QSvgRenderer renderer(absPath);
        if (renderer.isValid()) {
            img = QImage(QSize(w, h), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter painter(&img);
            renderer.render(&painter);
        }
    } else {
        QImageReader reader(absPath);
        reader.setAutoTransform(true);
        if (requestedSize.isValid() && !requestedSize.isEmpty())
            reader.setScaledSize(requestedSize);
        img = reader.read();
    }

    if (size && !img.isNull())
        *size = img.size();
    return img;
}

// ---------------------------------------------------------------------------
// PluginManager
// ---------------------------------------------------------------------------

PluginManager::PluginManager(QObject* parent)
    : QObject(parent)
    , m_processMgr(this) {
    connect(&m_processMgr, &PluginProcessManager::output, this, &PluginManager::processOutput);
    connect(&m_processMgr, &PluginProcessManager::finished, this, &PluginManager::processFinished);
    connect(I18n::instance(), &I18n::languageChanged, this, [this]() {
        // Refresh localized plugin strings (names, descriptions, contributed labels, palettes)
        emit pluginsChanged();
    });
}

PluginManager::~PluginManager() {
    unloadAllNativePlugins();
}

PluginManager* PluginManager::instance() {
    static PluginManager s_instance;
    return &s_instance;
}

PluginManager* PluginManager::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    PluginManager* inst = instance();
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

void PluginManager::setPluginDirsOverride(const QStringList& dirs) {
    m_pluginDirsOverride = dirs;
}

void PluginManager::setConfigDirOverride(const QString& dir) {
    m_configDirOverride = dir;
}

QStringList PluginManager::discoveryDirs() const {
    if (!m_pluginDirsOverride.isEmpty())
        return m_pluginDirsOverride;
    return defaultDiscoveryDirs();
}

QString PluginManager::configRootDir() const {
    if (!m_configDirOverride.isEmpty())
        return m_configDirOverride;
    return defaultConfigRootDir();
}

QString PluginManager::userPluginsDir() const {
    if (!m_pluginDirsOverride.isEmpty())
        return m_pluginDirsOverride.first();
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    return dataHome + QStringLiteral("/nest/plugins");
}

QString PluginManager::pluginsStateFilePath() const {
    return configRootDir() + QStringLiteral("/plugins.json");
}

QString PluginManager::pluginConfigPath(const QString& pluginId) const {
    return configRootDir() + QStringLiteral("/plugins/") + pluginId + QStringLiteral(".json");
}

QString PluginManager::pluginDataPath(const QString& pluginId) const {
    QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    const QString dir = dataHome + QStringLiteral("/nest/plugin-data/") + pluginId;
    QDir().mkpath(dir);
    return dir;
}

QString PluginManager::pluginDirForId(const QString& pluginId) const {
    QMutexLocker locker(&m_mutex);
    const int idx = m_pluginIndexById.value(pluginId, -1);
    return (idx >= 0 && idx < m_plugins.size()) ? m_plugins.at(idx).dir : QString();
}

QString PluginManager::sanitizeSubPath(const QString& relPath) {
    const QString cleaned = QDir::cleanPath(relPath.trimmed());
    if (cleaned.isEmpty() || cleaned == QLatin1String(".") ||
        cleaned.startsWith(QLatin1Char('/')) || cleaned.startsWith(QLatin1String(".."))) {
        return {};
    }
    return cleaned;
}

void PluginManager::initialize(QQmlEngine* engine) {
    m_engine = engine;
    loadPluginsState();
    scanAndLoadAll();
    m_initialized = true;
    emit pluginsChanged();
}

void PluginManager::loadPluginsState() {
    m_enabledOverrides.clear();
    QFile f(pluginsStateFilePath());
    if (!f.exists() || !f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject enabledObj = doc.object().value(QStringLiteral("enabled")).toObject();
    for (auto it = enabledObj.constBegin(); it != enabledObj.constEnd(); ++it) {
        if (it.value().isBool())
            m_enabledOverrides.insert(it.key(), it.value().toBool());
    }
}

void PluginManager::savePluginsState() const {
    const QString fp = pluginsStateFilePath();
    QDir().mkpath(QFileInfo(fp).absolutePath());
    QJsonObject enabledObj;
    for (auto it = m_enabledOverrides.constBegin(); it != m_enabledOverrides.constEnd(); ++it)
        enabledObj.insert(it.key(), it.value());
    QJsonObject root;
    root.insert(QStringLiteral("enabled"), enabledObj);
    QSaveFile sf(fp);
    if (sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        sf.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        sf.commit();
    }
}

void PluginManager::unloadNativePlugin(PluginRecord& rec) {
    m_processMgr.cancelAllForPlugin(rec.id);
    if (rec.native) {
        rec.native->shutdown();
        rec.native = nullptr;
    }
    if (rec.loader) {
        rec.loader->unload();
        delete rec.loader;
        rec.loader = nullptr;
    }
    if (rec.hostContext) {
        delete rec.hostContext;
        rec.hostContext = nullptr;
    }
}

void PluginManager::unloadAllNativePlugins() {
    for (PluginRecord& rec : m_plugins)
        unloadNativePlugin(rec);
}

void PluginManager::loadNativePlugin(PluginRecord& rec) {
    if (!rec.enabled || rec.hasError || rec.library.isEmpty())
        return;

    const QString soPath = resolveFileRef(rec.dir, rec.library);
    if (soPath.isEmpty() || !QFileInfo::exists(soPath)) {
        rec.hasError = true;
        rec.errorString = QStringLiteral("Native library not found: %1").arg(rec.library);
        return;
    }

    auto* loader = new QPluginLoader(soPath, this);
    QObject* inst = loader->instance();
    if (!inst) {
        rec.hasError = true;
        rec.errorString = loader->errorString();
        delete loader;
        return;
    }

    auto* iface = qobject_cast<nest::plugin::NestPluginInterface*>(inst);
    if (!iface) {
        rec.hasError = true;
        rec.errorString = QStringLiteral("Invalid plugin interface in %1").arg(rec.library);
        loader->unload();
        delete loader;
        return;
    }

    if (iface->apiVersion() != nest::plugin::NEST_PLUGIN_API_VERSION) {
        rec.hasError = true;
        rec.errorString = QStringLiteral("Incompatible native API version %1 (expected %2)")
                              .arg(iface->apiVersion())
                              .arg(nest::plugin::NEST_PLUGIN_API_VERSION);
        loader->unload();
        delete loader;
        return;
    }

    if (!rec.qmlNamespace.isEmpty())
        iface->registerQmlTypes(rec.qmlNamespace.toUtf8().constData());

    auto* hostCtx = new PluginHostContext(this, rec.id, rec.dir, this);
    if (!iface->initialize(hostCtx)) {
        rec.hasError = true;
        rec.errorString = QStringLiteral("Plugin initialize() returned false");
        delete hostCtx;
        loader->unload();
        delete loader;
        return;
    }

    rec.loader = loader;
    rec.native = iface;
    rec.hostContext = hostCtx;
}

void PluginManager::scanAndLoadAll() {
    QMutexLocker locker(&m_mutex);
    unloadAllNativePlugins();
    m_plugins.clear();
    m_pluginIndexById.clear();

    const QString userDirClean = QDir::cleanPath(userPluginsDir());
    QSet<QString> seenIds;

    for (const QString& rootDir : discoveryDirs()) {
        QDir rd(rootDir);
        if (!rd.exists())
            continue;
        const QFileInfoList subDirs = rd.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo& sub : subDirs) {
            const QString pluginPath = sub.absoluteFilePath();
            const QString manifestPath = pluginPath + QStringLiteral("/plugin.json");
            if (!QFileInfo::exists(manifestPath))
                continue;

            PluginRecord rec;
            rec.dir = QDir::cleanPath(pluginPath);
            rec.isUserInstalled = (!userDirClean.isEmpty() && rec.dir.startsWith(userDirClean + QLatin1Char('/')));

            QFile mf(manifestPath);
            if (!mf.open(QIODevice::ReadOnly)) {
                rec.id = sub.fileName();
                rec.nameRaw = sub.fileName();
                rec.hasError = true;
                rec.errorString = QStringLiteral("Cannot open plugin.json");
                if (!seenIds.contains(rec.id)) {
                    seenIds.insert(rec.id);
                    m_pluginIndexById.insert(rec.id, m_plugins.size());
                    m_plugins.append(std::move(rec));
                }
                continue;
            }

            QJsonParseError parseErr{};
            const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll(), &parseErr);
            if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
                rec.id = sub.fileName();
                rec.nameRaw = sub.fileName();
                rec.hasError = true;
                rec.errorString = QStringLiteral("Invalid plugin.json: %1").arg(parseErr.errorString());
                if (!seenIds.contains(rec.id)) {
                    seenIds.insert(rec.id);
                    m_pluginIndexById.insert(rec.id, m_plugins.size());
                    m_plugins.append(std::move(rec));
                }
                continue;
            }

            const QJsonObject obj = doc.object();
            const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
            if (!isValidPluginId(id)) {
                rec.id = sub.fileName();
                rec.nameRaw = obj.value(QStringLiteral("name")).toString(sub.fileName());
                rec.hasError = true;
                rec.errorString = QStringLiteral("Missing or invalid plugin id");
                if (!seenIds.contains(rec.id)) {
                    seenIds.insert(rec.id);
                    m_pluginIndexById.insert(rec.id, m_plugins.size());
                    m_plugins.append(std::move(rec));
                }
                continue;
            }

            if (seenIds.contains(id))
                continue;
            seenIds.insert(id);

            rec.id = id;
            rec.apiVersion = obj.value(QStringLiteral("apiVersion")).toInt(0);
            rec.builtin = obj.value(QStringLiteral("builtin")).toBool(false);
            rec.nameRaw = obj.value(QStringLiteral("name")).toString(id);
            rec.descRaw = obj.value(QStringLiteral("description")).toString();
            rec.version = obj.value(QStringLiteral("version")).toString(QStringLiteral("1.0.0"));
            rec.author = obj.value(QStringLiteral("author")).toString();
            rec.icon = obj.value(QStringLiteral("icon")).toString(QStringLiteral("extension"));
            rec.defaultEnabled = obj.value(QStringLiteral("defaultEnabled")).toBool(true);
            rec.defaultLanguage = obj.value(QStringLiteral("defaultLanguage")).toString(QStringLiteral("en")).toLower();
            rec.i18nDir = sanitizeSubPath(obj.value(QStringLiteral("i18nDir")).toString(QStringLiteral("i18n")));
            rec.permissions = jsonStringList(obj.value(QStringLiteral("permissions")));
            rec.library = sanitizeSubPath(obj.value(QStringLiteral("library")).toString());
            rec.qmlNamespace = obj.value(QStringLiteral("qmlNamespace")).toString().trimmed();
            rec.settingsPage = sanitizeSubPath(obj.value(QStringLiteral("settingsPage")).toString());
            rec.settingsSchema = obj.value(QStringLiteral("settingsSchema")).toArray().toVariantList();
            rec.desktopApp = obj.value(QStringLiteral("desktopApp")).toObject();
            rec.contributes = obj.value(QStringLiteral("contributes")).toObject();

            if (rec.apiVersion != nest::plugin::NEST_PLUGIN_API_VERSION) {
                rec.hasError = true;
                rec.errorString = QStringLiteral("Incompatible apiVersion %1 (expected %2)")
                                      .arg(rec.apiVersion)
                                      .arg(nest::plugin::NEST_PLUGIN_API_VERSION);
                rec.enabled = false;
            } else {
                rec.enabled = m_enabledOverrides.contains(rec.id)
                    ? m_enabledOverrides.value(rec.id)
                    : rec.defaultEnabled;
            }

            // Parse lightweight typed descriptors for fast querying
            if (rec.enabled && !rec.hasError) {
                const QJsonArray viewersArr = rec.contributes.value(QStringLiteral("viewers")).toArray();
                for (const QJsonValue& vv : viewersArr) {
                    const QJsonObject vo = vv.toObject();
                    const QString vid = vo.value(QStringLiteral("id")).toString().trimmed();
                    const QString qmlRel = sanitizeSubPath(vo.value(QStringLiteral("qml")).toString());
                    if (vid.isEmpty() || qmlRel.isEmpty())
                        continue;
                    ViewerDef vd;
                    vd.pluginId = rec.id;
                    vd.viewerId = vid;
                    vd.key = rec.id + QLatin1Char(':') + vid;
                    vd.nameRaw = vo.value(QStringLiteral("name")).toString(rec.nameRaw);
                    vd.descRaw = vo.value(QStringLiteral("description")).toString(rec.descRaw);
                    vd.icon = vo.value(QStringLiteral("icon")).toString(rec.icon);
                    for (const QString& ext : jsonStringList(vo.value(QStringLiteral("extensions"))))
                        vd.extensions.append(ext.toLower());
                    for (const QString& mt : jsonStringList(vo.value(QStringLiteral("mimeTypes"))))
                        vd.mimeTypes.append(mt.toLower());
                    vd.priority = vo.value(QStringLiteral("priority")).toInt(0);
                    vd.overrideBuiltin = vo.value(QStringLiteral("overrideBuiltin")).toBool(false);
                    vd.qml = qmlRel;
                    vd.dockQml = sanitizeSubPath(vo.value(QStringLiteral("dockQml")).toString());
                    rec.viewers.append(std::move(vd));
                }

                const QJsonArray pagesArr = rec.contributes.value(QStringLiteral("pages")).toArray();
                for (const QJsonValue& pv : pagesArr) {
                    const QJsonObject po = pv.toObject();
                    const QString pid = po.value(QStringLiteral("id")).toString().trimmed();
                    const QString qmlRel = sanitizeSubPath(po.value(QStringLiteral("qml")).toString());
                    if (pid.isEmpty() || qmlRel.isEmpty())
                        continue;
                    PageDef pd;
                    pd.pluginId = rec.id;
                    pd.pageId = pid;
                    pd.nameRaw = po.value(QStringLiteral("name")).toString(rec.nameRaw);
                    pd.icon = po.value(QStringLiteral("icon")).toString(rec.icon);
                    pd.qml = qmlRel;
                    pd.dockQml = sanitizeSubPath(po.value(QStringLiteral("dockQml")).toString());
                    pd.showNavBar = po.value(QStringLiteral("showNavBar")).toBool(false);
                    pd.showTabBar = po.value(QStringLiteral("showTabBar")).toBool(true);
                    pd.showSidebar = po.contains(QStringLiteral("showSidebar"))
                        ? po.value(QStringLiteral("showSidebar")).toBool(true)
                        : pd.showNavBar;
                    const QString sm = po.value(QStringLiteral("surfaceMode")).toString(QStringLiteral("tab")).trimmed();
                    pd.surfaceMode = (sm == QLatin1String("overlay") || sm == QLatin1String("standalone"))
                        ? sm : QStringLiteral("tab");
                    rec.pages.append(std::move(pd));
                }

                const QJsonArray panelsArr = rec.contributes.value(QStringLiteral("bottomPanels")).toArray();
                for (const QJsonValue& bpv : panelsArr) {
                    const QJsonObject bpo = bpv.toObject();
                    const QString bpid = bpo.value(QStringLiteral("id")).toString().trimmed();
                    const QString qmlRel = sanitizeSubPath(bpo.value(QStringLiteral("qml")).toString());
                    if (bpid.isEmpty() || qmlRel.isEmpty())
                        continue;
                    BottomPanelDef bd;
                    bd.pluginId = rec.id;
                    bd.panelId = bpid;
                    bd.qml = qmlRel;
                    bd.position = bpo.value(QStringLiteral("position")).toString(QStringLiteral("aboveMusic"));
                    bd.fullscreenVisible = bpo.value(QStringLiteral("fullscreenVisible")).toBool(false);
                    rec.bottomPanels.append(std::move(bd));
                }

                const QJsonArray thumbsArr = rec.contributes.value(QStringLiteral("thumbnailers")).toArray();
                for (const QJsonValue& tv : thumbsArr) {
                    const QJsonObject to = tv.toObject();
                    ExternalToolDef td;
                    td.pluginId = rec.id;
                    td.id = to.value(QStringLiteral("id")).toString();
                    for (const QString& e : jsonStringList(to.value(QStringLiteral("extensions"))))
                        td.extensions.append(e.toLower());
                    for (const QString& m : jsonStringList(to.value(QStringLiteral("mimeTypes"))))
                        td.mimeTypes.append(m.toLower());
                    td.command = to.value(QStringLiteral("command")).toString();
                    td.args = jsonStringList(to.value(QStringLiteral("args")));
                    td.native = to.value(QStringLiteral("native")).toBool(false);
                    rec.thumbnailers.append(std::move(td));
                }

                const QJsonArray metaArr = rec.contributes.value(QStringLiteral("metadataProviders")).toArray();
                for (const QJsonValue& mv : metaArr) {
                    const QJsonObject mo = mv.toObject();
                    ExternalToolDef md;
                    md.pluginId = rec.id;
                    md.id = mo.value(QStringLiteral("id")).toString();
                    for (const QString& e : jsonStringList(mo.value(QStringLiteral("extensions"))))
                        md.extensions.append(e.toLower());
                    for (const QString& m : jsonStringList(mo.value(QStringLiteral("mimeTypes"))))
                        md.mimeTypes.append(m.toLower());
                    md.command = mo.value(QStringLiteral("command")).toString();
                    md.args = jsonStringList(mo.value(QStringLiteral("args")));
                    md.native = mo.value(QStringLiteral("native")).toBool(false);
                    rec.metadataProviders.append(std::move(md));
                }

                const QJsonArray vfsArr = rec.contributes.value(QStringLiteral("vfs")).toArray();
                for (const QJsonValue& vv : vfsArr) {
                    const QJsonObject vo = vv.toObject();
                    const QString sch = vo.value(QStringLiteral("scheme")).toString().trimmed().toLower();
                    if (sch.isEmpty())
                        continue;
                    ExternalToolDef vd;
                    vd.pluginId = rec.id;
                    vd.scheme = sch;
                    vd.nameRaw = vo.value(QStringLiteral("name")).toString(sch);
                    vd.icon = vo.value(QStringLiteral("icon")).toString(rec.icon);
                    vd.command = vo.value(QStringLiteral("command")).toString();
                    vd.native = vo.value(QStringLiteral("native")).toBool(false);
                    rec.vfsProviders.append(std::move(vd));
                }

                const QJsonValue tpVal = rec.contributes.value(QStringLiteral("terminalProvider"));
                if (tpVal.isObject()) {
                    const QJsonObject tpo = tpVal.toObject();
                    rec.hasTerminalProvider = true;
                    rec.terminalPageId = tpo.value(QStringLiteral("pageId")).toString(QStringLiteral("terminal"));
                    rec.terminalModeKey = tpo.value(QStringLiteral("modeSettingKey")).toString(QStringLiteral("openMode"));
                }
            }

            m_pluginIndexById.insert(rec.id, m_plugins.size());
            m_plugins.append(std::move(rec));
        }
    }

    // Load native libraries for enabled plugins
    for (PluginRecord& rec : m_plugins) {
        if (rec.enabled && !rec.hasError && !rec.library.isEmpty())
            loadNativePlugin(rec);
    }

    locker.unlock();
    applyDynamicContributes();
}

void PluginManager::applyDynamicContributes() {
    auto* i18n = I18n::instance();
    auto* colours = nest::theme::Colours::instance();

    i18n->clearExternalLanguages();
    colours->clearCustomPalettes();

    QList<QPair<QString, QJsonObject>> palettesToReg;
    struct LangEntry {
        QString code;
        QString name;
        QString file;
        QString rule;
    };
    QList<LangEntry> langsToReg;

    {
        QMutexLocker locker(&m_mutex);
        for (const PluginRecord& rec : m_plugins) {
            if (!rec.enabled || rec.hasError)
                continue;

            const QJsonArray langs = rec.contributes.value(QStringLiteral("languages")).toArray();
            for (const QJsonValue& lv : langs) {
                const QJsonObject lo = lv.toObject();
                const QString code = lo.value(QStringLiteral("code")).toString().trimmed().toLower();
                const QString name = lo.value(QStringLiteral("name")).toString().trimmed();
                const QString rel = sanitizeSubPath(lo.value(QStringLiteral("file")).toString());
                const QString rule = lo.value(QStringLiteral("pluralRule")).toString(QStringLiteral("germanic"));
                const QString abs = resolveFileRef(rec.dir, rel);
                if (!code.isEmpty() && !abs.isEmpty() && QFileInfo::exists(abs))
                    langsToReg.append({ code, name, abs, rule });
            }

            const QJsonArray pals = rec.contributes.value(QStringLiteral("palettes")).toArray();
            for (const QJsonValue& pv : pals) {
                const QJsonObject po = pv.toObject();
                if (!po.value(QStringLiteral("id")).toString().trimmed().isEmpty())
                    palettesToReg.append({ rec.id, po });
            }
        }
    }

    for (const auto& le : langsToReg)
        i18n->registerExternalLanguage(le.code, le.name, le.file, le.rule);

    for (const auto& pair : palettesToReg) {
        const QString& pluginId = pair.first;
        const QJsonObject& po = pair.second;
        nest::theme::CustomPaletteDef def;
        def.id = QStringLiteral("plugin:%1:%2").arg(pluginId, po.value(QStringLiteral("id")).toString().trimmed());
        def.pluginId = pluginId;
        def.name = resolveText(pluginId, po.value(QStringLiteral("name")).toString(def.id));
        def.accentAware = (po.value(QStringLiteral("mode")).toString().trimmed().toLower() == QLatin1String("accent"));
        def.lightRoles = parseColorRoleMap(po.value(QStringLiteral("light")).toObject());
        def.darkRoles = parseColorRoleMap(po.value(QStringLiteral("dark")).toObject());
        if (!def.lightRoles.isEmpty() || !def.darkRoles.isEmpty())
            colours->registerCustomPalette(def);
    }

    // Re-evaluate theme in case the active themeVariant is from a plugin palette
    colours->setThemeVariant(AppController::instance()->themeVariant());

    if (!m_skipDesktopSync) {
        QStringList mimes = allPluginViewerMimeTypes();
        std::sort(mimes.begin(), mimes.end());
        const QString sig = mimes.join(QLatin1Char(';'));
        if (sig != m_lastSyncedMimeSig) {
            m_lastSyncedMimeSig = sig;
            AppController::instance()->syncDesktopMimeAssociations();
        }
    }
}

void PluginManager::ensureI18nCatalog(const PluginRecord& rec, const QString& lang) const {
    if (lang.isEmpty() || rec.i18nCache.contains(lang) || rec.i18nDir.isEmpty())
        return;
    QHash<QString, QString> table;
    const QString path = resolveFileRef(rec.dir, rec.i18nDir + QLatin1Char('/') + lang + QStringLiteral(".json"));
    if (!path.isEmpty()) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                table.reserve(obj.size());
                for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
                    if (it.value().isString())
                        table.insert(it.key(), it.value().toString());
                }
            }
        }
    }
    rec.i18nCache.insert(lang, std::move(table));
}

QString PluginManager::pluginTr(const QString& pluginId, const QString& key, const QString& fallback) const {
    if (key.isEmpty())
        return fallback;
    QMutexLocker locker(&m_mutex);
    const int idx = m_pluginIndexById.value(pluginId, -1);
    if (idx < 0 || idx >= m_plugins.size())
        return fallback.isEmpty() ? key : fallback;

    const PluginRecord& rec = m_plugins.at(idx);
    const QString activeLang = I18n::instance()->language();
    const QStringList candidates = { activeLang, rec.defaultLanguage, QStringLiteral("en") };
    for (const QString& lang : candidates) {
        if (lang.isEmpty())
            continue;
        ensureI18nCatalog(rec, lang);
        const auto catIt = rec.i18nCache.constFind(lang);
        if (catIt != rec.i18nCache.constEnd()) {
            const auto keyIt = catIt.value().constFind(key);
            if (keyIt != catIt.value().constEnd())
                return keyIt.value();
        }
    }
    return fallback.isEmpty() ? key : fallback;
}

QString PluginManager::pluginArg1(const QString& pluginId, const QString& key, const QString& a1) const {
    return pluginTr(pluginId, key).arg(a1);
}

QString PluginManager::pluginArg2(const QString& pluginId, const QString& key, const QString& a1, const QString& a2) const {
    return pluginTr(pluginId, key).arg(a1, a2);
}

QString PluginManager::resolveText(const QString& pluginId, const QString& rawOrKey, const QString& fallback) const {
    if (rawOrKey.startsWith(QLatin1Char('@')) && rawOrKey.size() > 1)
        return pluginTr(pluginId, rawOrKey.mid(1), fallback);
    return rawOrKey.isEmpty() ? fallback : rawOrKey;
}

QString PluginManager::resolveIconSource(const QString& pluginId, const QString& iconVal) const {
    if (iconVal.contains(QLatin1Char('/')) || iconVal.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) ||
        iconVal.endsWith(QLatin1String(".png"), Qt::CaseInsensitive)) {
        return QStringLiteral("image://nest-plugin/%1/%2").arg(pluginId, iconVal);
    }
    return {};
}

QString PluginManager::resolveIconName(const QString& iconVal) const {
    if (iconVal.contains(QLatin1Char('/')) || iconVal.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) ||
        iconVal.endsWith(QLatin1String(".png"), Qt::CaseInsensitive)) {
        return QStringLiteral("extension");
    }
    return iconVal.isEmpty() ? QStringLiteral("extension") : iconVal;
}

QString PluginManager::resolvePluginUrl(const QString& pluginId, const QString& relativePath) const {
    const QString rel = sanitizeSubPath(relativePath);
    if (rel.isEmpty())
        return {};
    const QString dir = pluginDirForId(pluginId);
    const QString abs = resolveFileRef(dir, rel);
    return abs.isEmpty() ? QString() : QUrl::fromLocalFile(abs).toString();
}

QVariantList PluginManager::plugins() const {
    QMutexLocker locker(&m_mutex);
    QVariantList out;
    out.reserve(m_plugins.size());
    for (const PluginRecord& rec : m_plugins) {
        QVariantList resolvedSchema;
        for (const QVariant& sv : rec.settingsSchema) {
            QVariantMap sm = sv.toMap();
            sm.insert(QStringLiteral("label"), resolveText(rec.id, sm.value(QStringLiteral("label")).toString()));
            sm.insert(QStringLiteral("subtext"), resolveText(rec.id, sm.value(QStringLiteral("subtext")).toString()));
            if (sm.contains(QStringLiteral("options"))) {
                const QVariantList opts = sm.value(QStringLiteral("options")).toList();
                QVariantList rOpts;
                for (const QVariant& ov : opts) {
                    QVariantMap om = ov.toMap();
                    om.insert(QStringLiteral("label"), resolveText(rec.id, om.value(QStringLiteral("label")).toString()));
                    rOpts.append(om);
                }
                sm.insert(QStringLiteral("options"), rOpts);
            }
            resolvedSchema.append(sm);
        }

        const bool hasSettings = !rec.settingsPage.isEmpty() || !rec.settingsSchema.isEmpty();
        out.append(QVariantMap{
            { QStringLiteral("id"), rec.id },
            { QStringLiteral("name"), resolveText(rec.id, rec.nameRaw, rec.id) },
            { QStringLiteral("description"), resolveText(rec.id, rec.descRaw) },
            { QStringLiteral("version"), rec.version },
            { QStringLiteral("author"), rec.author },
            { QStringLiteral("icon"), resolveIconName(rec.icon) },
            { QStringLiteral("iconSource"), resolveIconSource(rec.id, rec.icon) },
            { QStringLiteral("enabled"), rec.enabled },
            { QStringLiteral("hasError"), rec.hasError },
            { QStringLiteral("errorString"), rec.errorString },
            { QStringLiteral("isUserInstalled"), rec.isUserInstalled },
            { QStringLiteral("isBuiltin"), rec.builtin },
            { QStringLiteral("canUninstall"), rec.isUserInstalled },
            { QStringLiteral("hasDesktopApp"), !rec.desktopApp.isEmpty() },
            { QStringLiteral("permissions"), rec.permissions },
            { QStringLiteral("hasSettings"), hasSettings },
            { QStringLiteral("settingsPageUrl"), resolvePluginUrl(rec.id, rec.settingsPage) },
            { QStringLiteral("settingsSchema"), resolvedSchema },
        });
    }
    return out;
}

QVariantList PluginManager::toolbarMenuItems() const {
    QMutexLocker locker(&m_mutex);
    QVariantList out;
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        const QJsonArray arr = rec.contributes.value(QStringLiteral("toolbarMenu")).toArray();
        for (const QJsonValue& v : arr) {
            const QJsonObject obj = v.toObject();
            const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
            if (id.isEmpty())
                continue;
            const QString ic = obj.value(QStringLiteral("icon")).toString(rec.icon);
            out.append(QVariantMap{
                { QStringLiteral("pluginId"), rec.id },
                { QStringLiteral("id"), id },
                { QStringLiteral("label"), resolveText(rec.id, obj.value(QStringLiteral("label")).toString(rec.nameRaw)) },
                { QStringLiteral("icon"), resolveIconName(ic) },
                { QStringLiteral("iconSource"), resolveIconSource(rec.id, ic) },
                { QStringLiteral("actionType"), obj.value(QStringLiteral("actionType")).toString() },
                { QStringLiteral("pageId"), obj.value(QStringLiteral("pageId")).toString() },
                { QStringLiteral("command"), obj.value(QStringLiteral("command")).toString() },
                { QStringLiteral("args"), jsonStringList(obj.value(QStringLiteral("args"))) },
                { QStringLiteral("when"), obj.value(QStringLiteral("when")).toObject().toVariantMap() },
            });
        }
    }
    return out;
}

QVariantList PluginManager::bottomPanels() const {
    QMutexLocker locker(&m_mutex);
    QVariantList out;
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        for (const BottomPanelDef& bp : rec.bottomPanels) {
            const QString url = resolvePluginUrl(rec.id, bp.qml);
            if (url.isEmpty())
                continue;
            out.append(QVariantMap{
                { QStringLiteral("pluginId"), rec.id },
                { QStringLiteral("panelId"), bp.panelId },
                { QStringLiteral("qmlUrl"), url },
                { QStringLiteral("position"), bp.position },
                { QStringLiteral("fullscreenVisible"), bp.fullscreenVisible },
            });
        }
    }
    return out;
}

QVariantList PluginManager::shortcuts() const {
    QMutexLocker locker(&m_mutex);
    QVariantList out;
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        const QJsonArray arr = rec.contributes.value(QStringLiteral("shortcuts")).toArray();
        for (const QJsonValue& v : arr) {
            const QJsonObject obj = v.toObject();
            const QString seq = obj.value(QStringLiteral("sequence")).toString().trimmed();
            if (seq.isEmpty())
                continue;
            out.append(QVariantMap{
                { QStringLiteral("pluginId"), rec.id },
                { QStringLiteral("id"), obj.value(QStringLiteral("id")).toString() },
                { QStringLiteral("sequence"), seq },
                { QStringLiteral("label"), resolveText(rec.id, obj.value(QStringLiteral("label")).toString()) },
                { QStringLiteral("actionType"), obj.value(QStringLiteral("actionType")).toString() },
                { QStringLiteral("pageId"), obj.value(QStringLiteral("pageId")).toString() },
                { QStringLiteral("command"), obj.value(QStringLiteral("command")).toString() },
                { QStringLiteral("scope"), obj.value(QStringLiteral("scope")).toString(QStringLiteral("global")) },
            });
        }
    }
    return out;
}

bool PluginManager::hasTerminalProvider() const {
    QMutexLocker locker(&m_mutex);
    for (const PluginRecord& rec : m_plugins) {
        if (rec.enabled && !rec.hasError && rec.hasTerminalProvider)
            return true;
    }
    return false;
}

QVariantMap PluginManager::terminalProviderInfo() const {
    QMutexLocker locker(&m_mutex);
    for (const PluginRecord& rec : m_plugins) {
        if (rec.enabled && !rec.hasError && rec.hasTerminalProvider) {
            return {
                { QStringLiteral("pluginId"), rec.id },
                { QStringLiteral("pageId"), rec.terminalPageId },
                { QStringLiteral("modeSettingKey"), rec.terminalModeKey },
            };
        }
    }
    return {};
}

QString PluginManager::resolvedTerminalMode() const {
    const QVariantMap info = terminalProviderInfo();
    if (info.isEmpty())
        return QStringLiteral("tab");
    const QString pid = info.value(QStringLiteral("pluginId")).toString();
    const QString key = info.value(QStringLiteral("modeSettingKey")).toString();
    return getSetting(pid, key, QStringLiteral("tab")).toString();
}

bool PluginManager::matchesWhenClause(const QVariantMap& when, const QVariantMap& ctx) {
    if (when.isEmpty())
        return true;

    const QVariantList paths = ctx.value(QStringLiteral("paths")).toList();
    const bool isDir = ctx.value(QStringLiteral("isDir")).toBool();
    const bool hasFile = ctx.value(QStringLiteral("hasFile")).toBool();
    const bool isWritable = ctx.value(QStringLiteral("writable")).toBool();

    if (when.value(QStringLiteral("singleOnly")).toBool() && paths.size() != 1)
        return false;
    if (when.value(QStringLiteral("dirOnly")).toBool() && !isDir)
        return false;
    if (when.value(QStringLiteral("fileOnly")).toBool() && !hasFile)
        return false;
    if (when.value(QStringLiteral("writableOnly")).toBool() && !isWritable)
        return false;

    const QStringList exts = when.value(QStringLiteral("extensions")).toStringList();
    const QStringList mimes = when.value(QStringLiteral("mimeTypes")).toStringList();
    if (!exts.isEmpty() || !mimes.isEmpty()) {
        if (paths.isEmpty())
            return false;
        QMimeDatabase db;
        for (const QVariant& pv : paths) {
            const QString p = pv.toString();
            const QFileInfo fi(p);
            const QString suffix = fi.suffix().toLower();
            const QMimeType mt = db.mimeTypeForFile(p, QMimeDatabase::MatchDefault);
            if (!matchExtAndMime(exts, mimes, suffix, mt.name().toLower(), mt.allAncestors()))
                return false;
        }
    }
    return true;
}

QVariantList PluginManager::contextMenuItems(const QString& menuId, const QVariantMap& context) const {
    QMutexLocker locker(&m_mutex);
    QVariantList out;
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        const QJsonArray arr = rec.contributes.value(QStringLiteral("contextMenus")).toArray();
        for (const QJsonValue& v : arr) {
            const QJsonObject obj = v.toObject();
            const QStringList menus = jsonStringList(obj.value(QStringLiteral("menus")));
            if (!menus.contains(menuId) && !menus.contains(QStringLiteral("any")))
                continue;
            const QVariantMap whenMap = obj.value(QStringLiteral("when")).toObject().toVariantMap();
            if (!matchesWhenClause(whenMap, context))
                continue;
            const QString ic = obj.value(QStringLiteral("icon")).toString(rec.icon);
            out.append(QVariantMap{
                { QStringLiteral("pluginId"), rec.id },
                { QStringLiteral("id"), obj.value(QStringLiteral("id")).toString() },
                { QStringLiteral("label"), resolveText(rec.id, obj.value(QStringLiteral("label")).toString(rec.nameRaw)) },
                { QStringLiteral("icon"), resolveIconName(ic) },
                { QStringLiteral("iconSource"), resolveIconSource(rec.id, ic) },
                { QStringLiteral("destructive"), obj.value(QStringLiteral("destructive")).toBool(false) },
                { QStringLiteral("secondary"), obj.value(QStringLiteral("secondary")).toBool(false) },
                { QStringLiteral("actionType"), obj.value(QStringLiteral("actionType")).toString() },
                { QStringLiteral("pageId"), obj.value(QStringLiteral("pageId")).toString() },
                { QStringLiteral("viewerId"), obj.value(QStringLiteral("viewerId")).toString() },
                { QStringLiteral("command"), obj.value(QStringLiteral("command")).toString() },
                { QStringLiteral("args"), jsonStringList(obj.value(QStringLiteral("args"))) },
            });
        }
    }
    return out;
}

QVariantMap PluginManager::matchViewerForPath(const QString& filePath, bool overrideOnly) const {
    const QVariantList list = viewersForPath(filePath);
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        if (overrideOnly && !m.value(QStringLiteral("overrideBuiltin")).toBool())
            continue;
        return m;
    }
    return {};
}

QVariantMap PluginManager::viewerInfoByKey(const QString& viewerKey) const {
    QMutexLocker locker(&m_mutex);
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        for (const ViewerDef& vd : rec.viewers) {
            if (vd.key == viewerKey) {
                return {
                    { QStringLiteral("pluginId"), vd.pluginId },
                    { QStringLiteral("viewerId"), vd.viewerId },
                    { QStringLiteral("key"), vd.key },
                    { QStringLiteral("name"), resolveText(rec.id, vd.nameRaw) },
                    { QStringLiteral("description"), resolveText(rec.id, vd.descRaw) },
                    { QStringLiteral("icon"), resolveIconName(vd.icon) },
                    { QStringLiteral("iconSource"), resolveIconSource(rec.id, vd.icon) },
                    { QStringLiteral("priority"), vd.priority },
                    { QStringLiteral("overrideBuiltin"), vd.overrideBuiltin },
                    { QStringLiteral("qmlUrl"), resolvePluginUrl(rec.id, vd.qml) },
                    { QStringLiteral("dockQmlUrl"), resolvePluginUrl(rec.id, vd.dockQml) },
                };
            }
        }
    }
    return {};
}

QVariantList PluginManager::viewersForPath(const QString& filePath) const {
    if (filePath.isEmpty())
        return {};
    const QFileInfo fi(filePath);
    const QString suffix = fi.suffix().toLower();
    QMimeDatabase db;
    const QMimeType mt = db.mimeTypeForFile(filePath, QMimeDatabase::MatchDefault);
    const QString mimeName = mt.name().toLower();
    const QStringList ancestors = mt.allAncestors();

    QList<QPair<int, QVariantMap>> matches;
    {
        QMutexLocker locker(&m_mutex);
        for (const PluginRecord& rec : m_plugins) {
            if (!rec.enabled || rec.hasError)
                continue;
            for (const ViewerDef& vd : rec.viewers) {
                if (!matchExtAndMime(vd.extensions, vd.mimeTypes, suffix, mimeName, ancestors))
                    continue;
                const QString qmlUrl = resolvePluginUrl(rec.id, vd.qml);
                if (qmlUrl.isEmpty())
                    continue;
                const QString dockUrl = resolvePluginUrl(rec.id, vd.dockQml);
                const int score = (vd.overrideBuiltin ? 1000 : 0) + vd.priority;
                matches.append({ score, QVariantMap{
                    { QStringLiteral("pluginId"), vd.pluginId },
                    { QStringLiteral("viewerId"), vd.viewerId },
                    { QStringLiteral("key"), vd.key },
                    { QStringLiteral("name"), resolveText(rec.id, vd.nameRaw) },
                    { QStringLiteral("description"), resolveText(rec.id, vd.descRaw) },
                    { QStringLiteral("icon"), resolveIconName(vd.icon) },
                    { QStringLiteral("iconSource"), resolveIconSource(rec.id, vd.icon) },
                    { QStringLiteral("priority"), vd.priority },
                    { QStringLiteral("overrideBuiltin"), vd.overrideBuiltin },
                    { QStringLiteral("qmlUrl"), qmlUrl },
                    { QStringLiteral("dockQmlUrl"), dockUrl },
                } });
            }
        }
    }

    std::stable_sort(matches.begin(), matches.end(),
        [](const auto& a, const auto& b) { return a.first > b.first; });

    QVariantList out;
    out.reserve(matches.size());
    for (const auto& pair : matches)
        out.append(pair.second);
    return out;
}

QStringList PluginManager::allPluginViewerMimeTypes() const {
    QSet<QString> mimes;
    QMimeDatabase db;
    QMutexLocker locker(&m_mutex);
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        for (const ViewerDef& vd : rec.viewers) {
            for (const QString& mt : vd.mimeTypes) {
                if (!mt.isEmpty())
                    mimes.insert(mt);
            }
            for (const QString& ext : vd.extensions) {
                const QMimeType resolved = db.mimeTypeForFile(QStringLiteral("file.") + ext, QMimeDatabase::MatchExtension);
                if (resolved.isValid() && !resolved.isDefault())
                    mimes.insert(resolved.name());
            }
        }
    }
    QStringList out = mimes.values();
    std::sort(out.begin(), out.end());
    return out;
}

QVariantMap PluginManager::pageInfo(const QString& uri) const {
    if (!uri.startsWith(QLatin1String("plugin://")))
        return { { QStringLiteral("valid"), false } };

    const QUrl url(uri);
    const QString pluginId = url.host();
    QString pageId = url.path();
    while (pageId.startsWith(QLatin1Char('/')))
        pageId.remove(0, 1);

    QVariantMap params;
    const QString queryStr = url.query(QUrl::FullyDecoded);
    if (!queryStr.isEmpty()) {
        const QStringList pairs = queryStr.split(QLatin1Char('&'), Qt::SkipEmptyParts);
        for (const QString& pair : pairs) {
            const int eq = pair.indexOf(QLatin1Char('='));
            if (eq > 0)
                params.insert(QUrl::fromPercentEncoding(pair.left(eq).toUtf8()),
                    QUrl::fromPercentEncoding(pair.mid(eq + 1).toUtf8()));
        }
    }

    QMutexLocker locker(&m_mutex);
    const int idx = m_pluginIndexById.value(pluginId, -1);
    if (idx < 0 || idx >= m_plugins.size())
        return { { QStringLiteral("valid"), false } };
    const PluginRecord& rec = m_plugins.at(idx);
    if (!rec.enabled || rec.hasError)
        return { { QStringLiteral("valid"), false } };

    for (const PageDef& pd : rec.pages) {
        if (pd.pageId == pageId) {
            const QString qmlUrl = resolvePluginUrl(rec.id, pd.qml);
            if (qmlUrl.isEmpty())
                break;
            return {
                { QStringLiteral("valid"), true },
                { QStringLiteral("pluginId"), rec.id },
                { QStringLiteral("pageId"), pd.pageId },
                { QStringLiteral("uri"), QStringLiteral("plugin://%1/%2").arg(rec.id, pd.pageId) },
                { QStringLiteral("title"), resolveText(rec.id, pd.nameRaw) },
                { QStringLiteral("icon"), resolveIconName(pd.icon) },
                { QStringLiteral("iconSource"), resolveIconSource(rec.id, pd.icon) },
                { QStringLiteral("qmlUrl"), qmlUrl },
                { QStringLiteral("dockQmlUrl"), resolvePluginUrl(rec.id, pd.dockQml) },
                { QStringLiteral("showNavBar"), pd.showNavBar },
                { QStringLiteral("showTabBar"), pd.showTabBar },
                { QStringLiteral("showSidebar"), pd.showSidebar },
                { QStringLiteral("surfaceMode"), pd.surfaceMode },
                { QStringLiteral("params"), params },
            };
        }
    }
    return { { QStringLiteral("valid"), false } };
}

QVariantMap PluginManager::matchViewerManifestOnly(const QString& filePath,
    const QStringList& overrideDirs, const QString& overrideConfigDir) {
    if (filePath.isEmpty())
        return {};

    const QString cfgDir = overrideConfigDir.isEmpty() ? defaultConfigRootDir() : overrideConfigDir;
    QHash<QString, bool> enabledOverrides;
    {
        QFile pf(cfgDir + QStringLiteral("/plugins.json"));
        if (pf.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(pf.readAll());
            const QJsonObject en = doc.object().value(QStringLiteral("enabled")).toObject();
            for (auto it = en.constBegin(); it != en.constEnd(); ++it) {
                if (it.value().isBool())
                    enabledOverrides.insert(it.key(), it.value().toBool());
            }
        }
    }

    QString mimeOverride;
    QMimeDatabase db;
    const QMimeType mt = db.mimeTypeForFile(filePath, QMimeDatabase::MatchDefault);
    const QString mimeName = mt.name().toLower();
    const QStringList ancestors = mt.allAncestors();
    const QString suffix = QFileInfo(filePath).suffix().toLower();

    {
        QFile sf(cfgDir + QStringLiteral("/settings.json"));
        if (sf.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(sf.readAll());
            const QJsonObject md = doc.object().value(QStringLiteral("mimeDefaults")).toObject();
            mimeOverride = md.value(mt.name()).toString();
        }
    }

    if (mimeOverride == QLatin1String("__nest_builtin__"))
        return {};
    if (!mimeOverride.isEmpty() && !mimeOverride.startsWith(QLatin1String("__nest_plugin__:")))
        return {};

    const QString wantedKey = mimeOverride.startsWith(QLatin1String("__nest_plugin__:"))
        ? mimeOverride.mid(QStringLiteral("__nest_plugin__:").size())
        : QString();

    const QStringList dirs = overrideDirs.isEmpty() ? defaultDiscoveryDirs() : overrideDirs;
    QSet<QString> seenIds;
    int bestScore = -1;
    QVariantMap bestMatch;

    for (const QString& rootDir : dirs) {
        QDir rd(rootDir);
        if (!rd.exists())
            continue;
        for (const QFileInfo& sub : rd.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            QFile mf(sub.absoluteFilePath() + QStringLiteral("/plugin.json"));
            if (!mf.open(QIODevice::ReadOnly))
                continue;
            const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll());
            if (!doc.isObject())
                continue;
            const QJsonObject obj = doc.object();
            const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
            if (!isValidPluginId(id) || seenIds.contains(id))
                continue;
            seenIds.insert(id);

            if (obj.value(QStringLiteral("apiVersion")).toInt(0) != nest::plugin::NEST_PLUGIN_API_VERSION)
                continue;
            const bool enabled = enabledOverrides.contains(id)
                ? enabledOverrides.value(id)
                : obj.value(QStringLiteral("defaultEnabled")).toBool(true);
            if (!enabled)
                continue;

            const QJsonArray viewers = obj.value(QStringLiteral("contributes")).toObject()
                .value(QStringLiteral("viewers")).toArray();
            for (const QJsonValue& vv : viewers) {
                const QJsonObject vo = vv.toObject();
                const QString vid = vo.value(QStringLiteral("id")).toString().trimmed();
                if (vid.isEmpty() || sanitizeSubPath(vo.value(QStringLiteral("qml")).toString()).isEmpty())
                    continue;
                const QString key = id + QLatin1Char(':') + vid;
                if (!wantedKey.isEmpty() && key != wantedKey)
                    continue;

                QStringList exts;
                for (const QString& e : jsonStringList(vo.value(QStringLiteral("extensions"))))
                    exts.append(e.toLower());
                QStringList mimes;
                for (const QString& m : jsonStringList(vo.value(QStringLiteral("mimeTypes"))))
                    mimes.append(m.toLower());

                if (!wantedKey.isEmpty() || matchExtAndMime(exts, mimes, suffix, mimeName, ancestors)) {
                    const bool ovr = vo.value(QStringLiteral("overrideBuiltin")).toBool(false);
                    const int prio = vo.value(QStringLiteral("priority")).toInt(0);
                    const int score = (key == wantedKey ? 100000 : 0) + (ovr ? 1000 : 0) + prio;
                    if (score > bestScore) {
                        bestScore = score;
                        bestMatch = {
                            { QStringLiteral("pluginId"), id },
                            { QStringLiteral("viewerId"), vid },
                            { QStringLiteral("key"), key },
                            { QStringLiteral("overrideBuiltin"), ovr },
                            { QStringLiteral("userSelected"), key == wantedKey },
                        };
                    }
                }
            }
        }
    }
    return bestMatch;
}

QVariantMap PluginManager::loadPluginSettingsFile(const QString& pluginId) const {
    if (m_settingsCache.contains(pluginId))
        return m_settingsCache.value(pluginId);

    QVariantMap result;
    QFile f(pluginConfigPath(pluginId));
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject())
            result = doc.object().toVariantMap();
    }
    return result;
}

void PluginManager::savePluginSettingsFile(const QString& pluginId, const QVariantMap& data) const {
    const QString fp = pluginConfigPath(pluginId);
    QDir().mkpath(QFileInfo(fp).absolutePath());
    QSaveFile sf(fp);
    if (sf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        sf.write(QJsonDocument(QJsonObject::fromVariantMap(data)).toJson(QJsonDocument::Indented));
        sf.commit();
    }
}

QVariant PluginManager::getSetting(const QString& pluginId, const QString& key, const QVariant& defaultValue) const {
    if (pluginId.isEmpty() || key.isEmpty())
        return defaultValue;
    QMutexLocker locker(&m_mutex);
    QVariantMap map = m_settingsCache.contains(pluginId) ? m_settingsCache.value(pluginId) : loadPluginSettingsFile(pluginId);
    if (!m_settingsCache.contains(pluginId))
        const_cast<PluginManager*>(this)->m_settingsCache.insert(pluginId, map);

    if (map.contains(key))
        return map.value(key);

    // Fallback to schema default if defaultValue is invalid
    if (!defaultValue.isValid()) {
        const int idx = m_pluginIndexById.value(pluginId, -1);
        if (idx >= 0 && idx < m_plugins.size()) {
            for (const QVariant& sv : m_plugins.at(idx).settingsSchema) {
                const QVariantMap sm = sv.toMap();
                if (sm.value(QStringLiteral("key")).toString() == key && sm.contains(QStringLiteral("default")))
                    return sm.value(QStringLiteral("default"));
            }
        }
    }
    return defaultValue;
}

void PluginManager::setSetting(const QString& pluginId, const QString& key, const QVariant& value) {
    if (pluginId.isEmpty() || key.isEmpty())
        return;
    {
        QMutexLocker locker(&m_mutex);
        QVariantMap map = m_settingsCache.contains(pluginId) ? m_settingsCache.value(pluginId) : loadPluginSettingsFile(pluginId);
        if (map.value(key) == value)
            return;
        map.insert(key, value);
        m_settingsCache.insert(pluginId, map);
        savePluginSettingsFile(pluginId, map);
    }
    emit pluginSettingChanged(pluginId, key, value);
}

QVariantMap PluginManager::allSettings(const QString& pluginId) const {
    QMutexLocker locker(&m_mutex);
    QVariantMap map = m_settingsCache.contains(pluginId) ? m_settingsCache.value(pluginId) : loadPluginSettingsFile(pluginId);
    const int idx = m_pluginIndexById.value(pluginId, -1);
    if (idx >= 0 && idx < m_plugins.size()) {
        for (const QVariant& sv : m_plugins.at(idx).settingsSchema) {
            const QVariantMap sm = sv.toMap();
            const QString k = sm.value(QStringLiteral("key")).toString();
            if (!k.isEmpty() && !map.contains(k) && sm.contains(QStringLiteral("default")))
                map.insert(k, sm.value(QStringLiteral("default")));
        }
    }
    return map;
}

void PluginManager::resetSettings(const QString& pluginId) {
    if (pluginId.isEmpty())
        return;
    {
        QMutexLocker locker(&m_mutex);
        m_settingsCache.remove(pluginId);
        QFile::remove(pluginConfigPath(pluginId));
    }
    emit pluginSettingChanged(pluginId, QString(), QVariant());
}

int PluginManager::runProcess(const QString& pluginId, const QString& program, const QStringList& args,
    const QString& workingDir, const QVariantMap& env) {
    return m_processMgr.run(pluginId, program, args, workingDir, env);
}

bool PluginManager::cancelProcess(int requestId) {
    return m_processMgr.cancel(requestId);
}

void PluginManager::emitHostEvent(const QString& eventName, const QVariantMap& payload) {
    emit hostEvent(eventName, payload);
}

QObject* PluginManager::createNativeObject(const QString& pluginId, const QString& typeName, QObject* parent) {
    QMutexLocker locker(&m_mutex);
    const int idx = m_pluginIndexById.value(pluginId, -1);
    if (idx < 0 || idx >= m_plugins.size())
        return nullptr;
    const PluginRecord& rec = m_plugins.at(idx);
    if (!rec.enabled || rec.hasError || !rec.native)
        return nullptr;
    return rec.native->createQmlObject(typeName, parent);
}

bool PluginManager::hasThumbnailerFor(const QString& mimeType, const QString& suffix) const {
    const QString lowMime = mimeType.toLower();
    const QString lowSuffix = suffix.toLower();
    QMutexLocker locker(&m_mutex);
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        for (const ExternalToolDef& td : rec.thumbnailers) {
            if (matchExtAndMime(td.extensions, td.mimeTypes, lowSuffix, lowMime, {}))
                return true;
        }
    }
    return false;
}

QImage PluginManager::generateThumbnail(const QString& path, const QString& mimeType, int targetPx) const {
    const QFileInfo fi(path);
    const QString lowSuffix = fi.suffix().toLower();
    const QString lowMime = mimeType.toLower();

    struct Match {
        nest::plugin::NestPluginInterface* native = nullptr;
        QString command;
        QStringList args;
        QString pluginDir;
    };
    QList<Match> candidates;
    {
        QMutexLocker locker(&m_mutex);
        for (const PluginRecord& rec : m_plugins) {
            if (!rec.enabled || rec.hasError)
                continue;
            for (const ExternalToolDef& td : rec.thumbnailers) {
                if (matchExtAndMime(td.extensions, td.mimeTypes, lowSuffix, lowMime, {}))
                    candidates.append({ td.native ? rec.native : nullptr, td.command, td.args, rec.dir });
            }
        }
    }

    for (const Match& m : candidates) {
        if (m.native) {
            const QImage img = m.native->generateThumbnail(path, mimeType, targetPx);
            if (!img.isNull())
                return img;
        } else if (!m.command.isEmpty()) {
            QString prog = m.command;
            const QString localTool = resolveFileRef(m.pluginDir, prog);
            if (!localTool.isEmpty())
                prog = localTool;
            QTemporaryDir tmp;
            if (!tmp.isValid())
                continue;
            const QString outFile = tmp.filePath(QStringLiteral("thumb.png"));
            QStringList args;
            for (QString a : m.args) {
                a.replace(QStringLiteral("{path}"), path);
                a.replace(QStringLiteral("{out}"), outFile);
                a.replace(QStringLiteral("{size}"), QString::number(targetPx));
                args.append(a);
            }
            QProcess proc;
            proc.start(prog, args);
            if (proc.waitForFinished(4000) && proc.exitStatus() == QProcess::NormalExit &&
                proc.exitCode() == 0 && QFileInfo::exists(outFile)) {
                QImage img(outFile, "PNG");
                if (!img.isNull())
                    return img;
            }
        }
    }
    return {};
}

QVariantList PluginManager::extractMetadata(const QString& path, const QString& mimeType) const {
    const QString lowSuffix = QFileInfo(path).suffix().toLower();
    const QString lowMime = mimeType.toLower();

    struct Match {
        nest::plugin::NestPluginInterface* native = nullptr;
        QString command;
        QStringList args;
        QString pluginDir;
    };
    QList<Match> candidates;
    {
        QMutexLocker locker(&m_mutex);
        for (const PluginRecord& rec : m_plugins) {
            if (!rec.enabled || rec.hasError)
                continue;
            for (const ExternalToolDef& md : rec.metadataProviders) {
                if (md.extensions.isEmpty() && md.mimeTypes.isEmpty())
                    candidates.append({ md.native ? rec.native : nullptr, md.command, md.args, rec.dir });
                else if (matchExtAndMime(md.extensions, md.mimeTypes, lowSuffix, lowMime, {}))
                    candidates.append({ md.native ? rec.native : nullptr, md.command, md.args, rec.dir });
            }
        }
    }

    QVariantList out;
    for (const Match& m : candidates) {
        if (m.native) {
            out.append(m.native->extractMetadata(path, mimeType));
        } else if (!m.command.isEmpty()) {
            QString prog = m.command;
            const QString localTool = resolveFileRef(m.pluginDir, prog);
            if (!localTool.isEmpty())
                prog = localTool;
            QStringList args;
            for (QString a : m.args) {
                a.replace(QStringLiteral("{path}"), path);
                a.replace(QStringLiteral("{mime}"), mimeType);
                args.append(a);
            }
            QProcess proc;
            proc.start(prog, args);
            if (proc.waitForFinished(2500) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
                const QJsonDocument doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
                if (doc.isArray()) {
                    for (const QJsonValue& rv : doc.array()) {
                        const QJsonObject ro = rv.toObject();
                        const QString label = ro.value(QStringLiteral("label")).toString();
                        const QString value = ro.value(QStringLiteral("value")).toString();
                        if (!label.isEmpty() && !value.isEmpty()) {
                            out.append(QVariantMap{
                                { QStringLiteral("key"), ro.value(QStringLiteral("key")).toString(QStringLiteral("plugin_meta")) },
                                { QStringLiteral("label"), label },
                                { QStringLiteral("value"), value },
                                { QStringLiteral("icon"), ro.value(QStringLiteral("icon")).toString(QStringLiteral("description")) },
                            });
                        }
                    }
                }
            }
        }
    }
    return out;
}

bool PluginManager::handlesVfsScheme(const QString& scheme) const {
    const QString low = scheme.trimmed().toLower();
    if (low.isEmpty())
        return false;
    QMutexLocker locker(&m_mutex);
    for (const PluginRecord& rec : m_plugins) {
        if (!rec.enabled || rec.hasError)
            continue;
        for (const ExternalToolDef& vd : rec.vfsProviders) {
            if (vd.scheme == low)
                return true;
        }
        if (rec.native && rec.native->handlesUriScheme(low))
            return true;
    }
    return false;
}

QVariantList PluginManager::listVirtualDirectory(const QString& uri, QString* errorOut) const {
    const QUrl u(uri);
    const QString scheme = u.scheme().toLower();
    nest::plugin::NestPluginInterface* native = nullptr;
    QString cmd;
    QString dir;
    {
        QMutexLocker locker(&m_mutex);
        for (const PluginRecord& rec : m_plugins) {
            if (!rec.enabled || rec.hasError)
                continue;
            for (const ExternalToolDef& vd : rec.vfsProviders) {
                if (vd.scheme == scheme) {
                    if (vd.native && rec.native)
                        native = rec.native;
                    else
                        cmd = vd.command;
                    dir = rec.dir;
                    break;
                }
            }
            if (!native && rec.native && rec.native->handlesUriScheme(scheme))
                native = rec.native;
            if (native || !cmd.isEmpty())
                break;
        }
    }

    if (native)
        return native->listVirtualDirectory(uri, errorOut);

    if (!cmd.isEmpty()) {
        QString prog = cmd;
        const QString localTool = resolveFileRef(dir, prog);
        if (!localTool.isEmpty())
            prog = localTool;
        QProcess proc;
        proc.start(prog, { QStringLiteral("list"), uri });
        if (proc.waitForFinished(5000) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
            const QJsonDocument doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
            if (doc.isArray())
                return doc.array().toVariantList();
        } else if (errorOut) {
            *errorOut = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        }
    }
    return {};
}

void PluginManager::setPluginEnabled(const QString& pluginId, bool enabled) {
    if (pluginId.isEmpty())
        return;
    m_enabledOverrides.insert(pluginId, enabled);
    savePluginsState();
    reloadPlugins();
}

namespace {

bool extractAndReadManifest(const QString& archivePath, QTemporaryDir& stage,
                            QString& sourceDirOut, QJsonObject& manifestOut, QString& errorOut) {
    QString local = archivePath;
    if (local.startsWith(QLatin1String("file://")))
        local = QUrl(local).toLocalFile();
    if (!QFileInfo::exists(local)) {
        errorOut = QStringLiteral("Archive file not found");
        return false;
    }
    if (!stage.isValid()) {
        errorOut = QStringLiteral("Failed to create temp directory");
        return false;
    }

    std::atomic_bool cancel{ false };
    bool needsPw = false;
    QString err;
    if (!ArchiveHelper::extractArchive(local, stage.path(), QString(), QString(), cancel, nullptr, nullptr, &needsPw, &err)) {
        errorOut = err.isEmpty() ? QStringLiteral("Failed to extract plugin archive") : err;
        return false;
    }

    if (QFileInfo::exists(stage.filePath(QStringLiteral("plugin.json")))) {
        sourceDirOut = stage.path();
    } else {
        const QFileInfoList subDirs = QDir(stage.path()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo& sub : subDirs) {
            if (QFileInfo::exists(sub.absoluteFilePath() + QStringLiteral("/plugin.json"))) {
                sourceDirOut = sub.absoluteFilePath();
                break;
            }
        }
    }

    if (sourceDirOut.isEmpty()) {
        errorOut = QStringLiteral("plugin.json not found in archive");
        return false;
    }

    QFile mf(sourceDirOut + QStringLiteral("/plugin.json"));
    if (!mf.open(QIODevice::ReadOnly)) {
        errorOut = QStringLiteral("Cannot read plugin.json");
        return false;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(mf.readAll());
    if (!doc.isObject()) {
        errorOut = QStringLiteral("Invalid plugin.json");
        return false;
    }

    manifestOut = doc.object();
    const QString id = manifestOut.value(QStringLiteral("id")).toString().trimmed();
    if (!isValidPluginId(id)) {
        errorOut = QStringLiteral("Invalid plugin id in plugin.json");
        return false;
    }
    return true;
}

QString resolveArchiveText(const QString& sourceDir, const QJsonObject& manifest,
                           const QString& i18nRel, const QString& rawOrKey, const QString& fallback) {
    if (!rawOrKey.startsWith(QLatin1Char('@')) || rawOrKey.size() <= 1)
        return rawOrKey.isEmpty() ? fallback : rawOrKey;
    const QString key = rawOrKey.mid(1);
    const QString defLang = manifest.value(QStringLiteral("defaultLanguage")).toString(QStringLiteral("en")).toLower();
    const QString activeLang = I18n::instance()->language();
    for (const QString& lang : { activeLang, defLang, QStringLiteral("en") }) {
        if (lang.isEmpty() || i18nRel.isEmpty())
            continue;
        const QString p = sourceDir + QLatin1Char('/') + i18nRel + QLatin1Char('/') + lang + QStringLiteral(".json");
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject() && doc.object().contains(key) && doc.object().value(key).isString())
            return doc.object().value(key).toString();
    }
    return fallback.isEmpty() ? key : fallback;
}

} // namespace

QVariantMap PluginManager::inspectPluginArchive(const QString& archivePath) const {
    QTemporaryDir stage;
    QString sourceDir;
    QJsonObject manifest;
    QString err;
    if (!extractAndReadManifest(archivePath, stage, sourceDir, manifest, err))
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), err } };

    const QString id = manifest.value(QStringLiteral("id")).toString().trimmed();
    const QString i18nRel = sanitizeSubPath(manifest.value(QStringLiteral("i18nDir")).toString(QStringLiteral("i18n")));
    const QString name = resolveArchiveText(sourceDir, manifest, i18nRel, manifest.value(QStringLiteral("name")).toString(id), id);
    const QString version = manifest.value(QStringLiteral("version")).toString(QStringLiteral("1.0.0"));
    const QStringList permissions = jsonStringList(manifest.value(QStringLiteral("permissions")));

    return {
        { QStringLiteral("ok"), true },
        { QStringLiteral("archivePath"), archivePath },
        { QStringLiteral("id"), id },
        { QStringLiteral("name"), name },
        { QStringLiteral("version"), version },
        { QStringLiteral("permissions"), permissions },
    };
}

QVariantMap PluginManager::installPluginArchive(const QString& archivePath) {
    QTemporaryDir stage;
    QString sourceDir;
    QJsonObject manifest;
    QString err;
    if (!extractAndReadManifest(archivePath, stage, sourceDir, manifest, err))
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), err } };

    const QString id = manifest.value(QStringLiteral("id")).toString().trimmed();

    const QString destBase = userPluginsDir();
    QDir().mkpath(destBase);
    const QString targetDir = destBase + QLatin1Char('/') + id;
    if (QFileInfo::exists(targetDir))
        QDir(targetDir).removeRecursively();

    // Copy extracted directory tree to targetDir (safe across filesystems)
    QDirIterator it(sourceDir, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    QDir srcRoot(sourceDir);
    QDir().mkpath(targetDir);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString rel = srcRoot.relativeFilePath(fi.absoluteFilePath());
        const QString dst = targetDir + QLatin1Char('/') + rel;
        if (fi.isDir()) {
            QDir().mkpath(dst);
        } else {
            QDir().mkpath(QFileInfo(dst).absolutePath());
            QFile::copy(fi.absoluteFilePath(), dst);
            if (fi.isExecutable())
                QFile::setPermissions(dst, fi.permissions());
        }
    }

    m_enabledOverrides.insert(id, true);
    savePluginsState();
    reloadPlugins();
    return { { QStringLiteral("ok"), true }, { QStringLiteral("id"), id } };
}

void PluginManager::openInstallPluginPicker() {
    const QString dlDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString startDir = (!dlDir.isEmpty() && QFileInfo::exists(dlDir)) ? dlDir : QDir::homePath();
    const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString resultFile = tmpDir + QStringLiteral("/nest-plugin-pick-") +
                               QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".txt");

    const QString title = I18n::instance()->tr(QStringLiteral("plugins_install_title"));
    const QStringList args{
        QStringLiteral("--open"),
        QStringLiteral("--title"), title,
        QStringLiteral("--filters"), QStringLiteral("Plugin Archives|zip,tar.gz,tgz,nest-plugin;All Files|*"),
        QStringLiteral("--result-file"), resultFile,
        startDir,
    };

    auto* proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
        [this, proc, resultFile](int exitCode, QProcess::ExitStatus exitStatus) {
            QString pickedPath;
            QFile f(resultFile);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                pickedPath = QString::fromUtf8(f.readAll()).trimmed();
                f.close();
            }
            QFile::remove(resultFile);
            if (exitStatus == QProcess::NormalExit && exitCode == 0 && !pickedPath.isEmpty()) {
                const QVariantMap info = inspectPluginArchive(pickedPath);
                if (!info.value(QStringLiteral("ok")).toBool()) {
                    const QString err = info.value(QStringLiteral("error")).toString();
                    emit pluginInstallFinished(false,
                        I18n::instance()->tr(QStringLiteral("plugins_install_fail")).arg(err));
                } else {
                    emit pluginArchivePicked(pickedPath, info);
                }
            }
            proc->deleteLater();
        });
    connect(proc, &QProcess::errorOccurred, this, [proc, resultFile](QProcess::ProcessError) {
        QFile::remove(resultFile);
        proc->deleteLater();
    });
    proc->start(QCoreApplication::applicationFilePath(), args);
}

bool PluginManager::isDesktopAppInstalled(const QString& pluginId) const {
    QString binName;
    QString desktopFile;
    {
        QMutexLocker locker(&m_mutex);
        const int idx = m_pluginIndexById.value(pluginId, -1);
        if (idx < 0 || idx >= m_plugins.size())
            return false;
        const QJsonObject& da = m_plugins.at(idx).desktopApp;
        if (da.isEmpty())
            return false;
        binName = da.value(QStringLiteral("binName")).toString().trimmed();
        desktopFile = da.value(QStringLiteral("desktopFile")).toString().trimmed();
    }
    if (binName.isEmpty() || desktopFile.isEmpty())
        return false;
    const QString bPath = QDir::homePath() + QStringLiteral("/.local/bin/") + binName;
    const QString dPath = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + QLatin1Char('/') + desktopFile;
    return QFileInfo::exists(bPath) && QFileInfo::exists(dPath);
}

bool PluginManager::installDesktopApp(const QString& pluginId) {
    QJsonObject da;
    QString pluginDir;
    QString name;
    QString comment;
    {
        QMutexLocker locker(&m_mutex);
        const int idx = m_pluginIndexById.value(pluginId, -1);
        if (idx < 0 || idx >= m_plugins.size())
            return false;
        const PluginRecord& rec = m_plugins.at(idx);
        da = rec.desktopApp;
        pluginDir = rec.dir;
        name = da.value(QStringLiteral("name")).toString();
        comment = resolveText(pluginId, da.value(QStringLiteral("comment")).toString());
    }
    const QString binName = da.value(QStringLiteral("binName")).toString().trimmed();
    const QString desktopFile = da.value(QStringLiteral("desktopFile")).toString().trimmed();
    const QString iconName = da.value(QStringLiteral("iconName")).toString(QStringLiteral("nest"));
    const QString iconSource = sanitizeSubPath(da.value(QStringLiteral("iconSource")).toString());
    const QString pageId = da.value(QStringLiteral("pageId")).toString(QStringLiteral("terminal"));
    const QString categories = da.value(QStringLiteral("categories")).toString(QStringLiteral("System;Utility;"));
    const QString keywords = da.value(QStringLiteral("keywords")).toString();
    if (binName.isEmpty() || desktopFile.isEmpty() || name.isEmpty())
        return false;

    const QString nestExe = QCoreApplication::applicationFilePath();
    const QString bPath = QDir::homePath() + QStringLiteral("/.local/bin/") + binName;
    const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    const QString dPath = appsDir + QLatin1Char('/') + desktopFile;
    const QString iconDst = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/icons/hicolor/scalable/apps/") + iconName + QStringLiteral(".svg");

    QDir().mkpath(QFileInfo(bPath).absolutePath());
    QDir().mkpath(QFileInfo(dPath).absolutePath());
    QDir().mkpath(QFileInfo(iconDst).absolutePath());

    if (!iconSource.isEmpty()) {
        const QString srcSvg = resolveFileRef(pluginDir, iconSource);
        if (!srcSvg.isEmpty() && QFileInfo::exists(srcSvg)) {
            QFile::remove(iconDst);
            QFile::copy(srcSvg, iconDst);
        }
    }

    QFile binF(bPath);
    if (!binF.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    const QByteArray script = QStringLiteral(
        "#!/bin/sh\n"
        "DIR=\"${1:-.}\"\n"
        "if [ -n \"$1\" ] && [ -d \"$1\" ]; then\n"
        "  exec \"%1\" --plugin-page \"plugin://%2/%3?cwd=$(python3 -c 'import urllib.parse,sys;print(urllib.parse.quote(sys.argv[1]))' \"$DIR\" 2>/dev/null || printf '%s' \"$DIR\")\" --standalone --window-title \"%4\" --window-icon \"%5\"\n"
        "else\n"
        "  exec \"%1\" --plugin-page \"plugin://%2/%3\" --standalone --window-title \"%4\" --window-icon \"%5\"\n"
        "fi\n").arg(nestExe, pluginId, pageId, name, iconName).toUtf8();
    binF.write(script);
    binF.close();
    binF.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                        QFileDevice::ReadGroup | QFileDevice::ExeGroup |
                        QFileDevice::ReadOther | QFileDevice::ExeOther);

    QFile df(dPath);
    if (!df.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    const QString desktopContent = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=%1\n"
        "Comment=%2\n"
        "Exec=\"%3\" %F\n"
        "Icon=%4\n"
        "Terminal=false\n"
        "Categories=%5\n"
        "Keywords=%6\n"
        "StartupWMClass=%1\n"
        "StartupNotify=true\n").arg(name, comment, bPath, iconName, categories, keywords);
    df.write(desktopContent.toUtf8());
    df.close();

    QProcess::startDetached(QStringLiteral("update-desktop-database"), { appsDir });
    QProcess::startDetached(QStringLiteral("gtk-update-icon-cache"),
        { QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons/hicolor") });

    emit desktopAppChanged(pluginId);
    return isDesktopAppInstalled(pluginId);
}

bool PluginManager::uninstallDesktopApp(const QString& pluginId) {
    QJsonObject da;
    {
        QMutexLocker locker(&m_mutex);
        const int idx = m_pluginIndexById.value(pluginId, -1);
        if (idx < 0 || idx >= m_plugins.size())
            return false;
        da = m_plugins.at(idx).desktopApp;
    }
    const QString binName = da.value(QStringLiteral("binName")).toString().trimmed();
    const QString desktopFile = da.value(QStringLiteral("desktopFile")).toString().trimmed();
    const QString iconName = da.value(QStringLiteral("iconName")).toString();
    if (binName.isEmpty() || desktopFile.isEmpty())
        return false;

    const QString bPath = QDir::homePath() + QStringLiteral("/.local/bin/") + binName;
    const QString appsDir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    const QString dPath = appsDir + QLatin1Char('/') + desktopFile;
    const QString iconDst = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/icons/hicolor/scalable/apps/") + iconName + QStringLiteral(".svg");

    if (QFileInfo::exists(bPath)) QFile::remove(bPath);
    if (QFileInfo::exists(dPath)) QFile::remove(dPath);
    if (!iconName.isEmpty() && QFileInfo::exists(iconDst)) QFile::remove(iconDst);
    QProcess::startDetached(QStringLiteral("update-desktop-database"), { appsDir });
    emit desktopAppChanged(pluginId);
    return !isDesktopAppInstalled(pluginId);
}

bool PluginManager::uninstallPlugin(const QString& pluginId) {
    const QString target = QDir::cleanPath(userPluginsDir() + QLatin1Char('/') + pluginId);
    const QString base = QDir::cleanPath(userPluginsDir());
    if (pluginId.isEmpty() || !target.startsWith(base + QLatin1Char('/')) || !QFileInfo::exists(target))
        return false;

    {
        QMutexLocker locker(&m_mutex);
        const int idx = m_pluginIndexById.value(pluginId, -1);
        if (idx >= 0 && idx < m_plugins.size())
            unloadNativePlugin(m_plugins[idx]);
    }
    const bool ok = QDir(target).removeRecursively();
    m_enabledOverrides.remove(pluginId);
    savePluginsState();
    reloadPlugins();
    return ok;
}

void PluginManager::openPluginsFolder() {
    const QString dir = userPluginsDir();
    QDir().mkpath(dir);
    AppController::instance()->openNewExplorerWindow(dir);
}

void PluginManager::reloadPlugins() {
    if (m_engine)
        m_engine->clearComponentCache();
    scanAndLoadAll();
    emit pluginsChanged();
}

void PluginManager::reportPluginError(const QString& pluginId, const QString& errorMessage) {
    if (pluginId.isEmpty())
        return;
    bool changed = false;
    {
        QMutexLocker locker(&m_mutex);
        const int idx = m_pluginIndexById.value(pluginId, -1);
        if (idx >= 0 && idx < m_plugins.size()) {
            m_plugins[idx].hasError = true;
            m_plugins[idx].errorString = errorMessage;
            changed = true;
        }
    }
    if (changed) {
        emit pluginErrorReported(pluginId, errorMessage);
        emit pluginsChanged();
    }
}

} // namespace nest::core
