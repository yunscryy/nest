#include "colours.hpp"

#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdbusinterface.h>
#include <qdbusmessage.h>
#include <qdbusmetatype.h>
#include <qdbuspendingcall.h>
#include <qdbuspendingreply.h>
#include <qcryptographichash.h>
#include <qdatetime.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qimagereader.h>
#include <qjsengine.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qmetaobject.h>
#include <qpalette.h>
#include <qqmlengine.h>
#include <qregularexpression.h>
#include <qsettings.h>
#include <qstandardpaths.h>
#include <qstylehints.h>
#include <qtconcurrentrun.h>

#include <algorithm>
#include <cmath>

#include "m3color.hpp"
#include "tokens.hpp"

using PortalSettingsMap = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(PortalSettingsMap)

namespace nest::theme {

namespace {

bool isCaelestiaSession() {
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") ||
        !qEnvironmentVariableIsEmpty("CAELESTIA_STATE_DIR")) {
        return true;
    }
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    return desktop.contains(QStringLiteral("caelestia")) || desktop.contains(QStringLiteral("hyprland"));
}

QColor parseHexColor(const QString& raw) {
    QString clean = raw.trimmed();
    if (clean.isEmpty())
        return {};
    if (!clean.startsWith(QLatin1Char('#')))
        clean.prepend(QLatin1Char('#'));
    return QColor(clean);
}

QColor parseIniColor(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty())
        return {};
    if (s.startsWith(QLatin1Char('#')))
        return QColor(s);
    const QStringList parts = s.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() >= 3) {
        bool okR = false, okG = false, okB = false;
        const int r = parts[0].trimmed().toInt(&okR);
        const int g = parts[1].trimmed().toInt(&okG);
        const int b = parts[2].trimmed().toInt(&okB);
        if (okR && okG && okB)
            return QColor(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
    }
    return QColor(s);
}

QColor parseGtkDefineColor(const QString& cssPath, const QStringList& names) {
    QFile f(cssPath);
    if (!f.exists() || !f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QString content = QString::fromUtf8(f.read(65536));
    for (const QString& varName : names) {
        static const QRegularExpression reHex(QStringLiteral("@define-color\\s+([A-Za-z0-9_-]+)\\s+(#[0-9A-Fa-f]{6,8})\\s*;"));
        auto it = reHex.globalMatch(content);
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.captured(1) == varName) {
                const QColor c(m.captured(2));
                if (c.isValid())
                    return c;
            }
        }
        static const QRegularExpression reRgb(QStringLiteral("@define-color\\s+([A-Za-z0-9_-]+)\\s+rgba?\\(\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)"));
        auto it2 = reRgb.globalMatch(content);
        while (it2.hasNext()) {
            const auto m = it2.next();
            if (m.captured(1) == varName) {
                return QColor(std::clamp(m.captured(2).toInt(), 0, 255),
                    std::clamp(m.captured(3).toInt(), 0, 255),
                    std::clamp(m.captured(4).toInt(), 0, 255));
            }
        }
    }
    return {};
}

void writeRoleMapToPalette(M3Palette* palette, const QHash<QString, QColor>& roles) {
    const QMetaObject* meta = palette->metaObject();
    for (auto it = roles.constBegin(); it != roles.constEnd(); ++it) {
        if (!it.value().isValid())
            continue;
        const QByteArray propName = (QStringLiteral("m3") + it.key()).toUtf8();
        const int idx = meta->indexOfProperty(propName.constData());
        if (idx >= 0)
            meta->property(idx).write(palette, it.value());
    }
}

QColor extractPortalAccent(const QVariant& v) {
    if (!v.isValid())
        return {};
    const QDBusArgument arg = v.value<QDBusArgument>();
    if (arg.currentType() == QDBusArgument::StructureType) {
        double r = -1, g = -1, b = -1;
        arg.beginStructure();
        if (!arg.atEnd())
            arg >> r;
        if (!arg.atEnd())
            arg >> g;
        if (!arg.atEnd())
            arg >> b;
        arg.endStructure();
        if (r >= 0.0 && r <= 1.0 && g >= 0.0 && g <= 1.0 && b >= 0.0 && b <= 1.0)
            return QColor::fromRgbF(static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), 1.0f);
    }
    return {};
}

qreal computeImageLuminance(const QString& path) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QSize sz = reader.size();
    if (sz.isValid() && (sz.width() > 128 || sz.height() > 128)) {
        sz.scale(128, 128, Qt::KeepAspectRatio);
        reader.setScaledSize(sz);
    }
    QImage img = reader.read();
    if (img.isNull())
        return -1.0;
    if (img.format() != QImage::Format_ARGB32)
        img = img.convertToFormat(QImage::Format_ARGB32);

    const uchar* data = img.bits();
    const int width = img.width();
    const int height = img.height();
    const qsizetype bytesPerLine = img.bytesPerLine();
    qreal totalLuminance = 0.0;
    int count = 0;

    for (int y = 0; y < height; ++y) {
        const uchar* line = data + y * bytesPerLine;
        for (int x = 0; x < width; ++x) {
            const uchar* px = line + static_cast<qsizetype>(x) * 4;
            if (px[3] == 0)
                continue;
            const qreal r = px[2] / 255.0;
            const qreal g = px[1] / 255.0;
            const qreal b = px[0] / 255.0;
            totalLuminance += std::sqrt(0.299 * r * r + 0.587 * g * g + 0.114 * b * b);
            ++count;
        }
    }
    return count > 0 ? (totalLuminance / count) : -1.0;
}

QString currentQuickshellSessionKey() {
    QString runtimeRoot = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeRoot.isEmpty())
        runtimeRoot = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtimeRoot.isEmpty()) {
        QDir byIdDir(runtimeRoot + QStringLiteral("/quickshell/by-id"));
        if (byIdDir.exists()) {
            const QFileInfoList entries = byIdDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            if (!entries.isEmpty()) {
                QStringList parts;
                parts.reserve(entries.size());
                for (const QFileInfo& fi : entries)
                    parts.append(fi.fileName() + QLatin1Char(':') + QString::number(fi.lastModified().toMSecsSinceEpoch()));
                return parts.join(QLatin1Char(','));
            }
        }
    }
    QFile bootId(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (bootId.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString::fromLatin1(bootId.readAll()).trimmed();
    return {};
}

QString sessionWallLumCachePath() {
    QString runtimeRoot = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeRoot.isEmpty())
        runtimeRoot = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtimeRoot.isEmpty())
        return {};
    return runtimeRoot + QStringLiteral("/nest-caelestia-wall-lum.txt");
}

void saveSessionWallLuminance(qreal lum) {
    if (lum < 0.0)
        return;
    const QString path = sessionWallLumCachePath();
    const QString key = currentQuickshellSessionKey();
    if (path.isEmpty() || key.isEmpty())
        return;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        f.write(key.toUtf8());
        f.write("\n");
        f.write(QByteArray::number(lum, 'g', 12));
        f.write("\n");
    }
}

bool loadSessionWallLuminance(qreal* outLum) {
    const QString path = sessionWallLumCachePath();
    const QString expectedKey = currentQuickshellSessionKey();
    if (path.isEmpty() || expectedKey.isEmpty() || !QFileInfo::exists(path))
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString savedKey = QString::fromUtf8(f.readLine()).trimmed();
    const QString lumLine = QString::fromUtf8(f.readLine()).trimmed();
    if (savedKey != expectedKey || lumLine.isEmpty())
        return false;
    bool ok = false;
    const qreal lum = lumLine.toDouble(&ok);
    if (!ok || lum < 0.0 || lum > 1.0)
        return false;
    if (outLum)
        *outLum = lum;
    return true;
}

} // namespace

Colours::Colours(QObject* parent)
    : QObject(parent)
    , m_palette(new M3Palette(this))
    , m_tPalette(new M3Palette(this))
    , m_ui(new UiColours(this)) {
    qDBusRegisterMetaType<PortalSettingsMap>();

    QString stateRoot = qEnvironmentVariable("XDG_STATE_HOME");
    if (stateRoot.isEmpty()) {
        const QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
        stateRoot = home + QStringLiteral("/.local/state");
    }
    m_caelestiaStateDir = stateRoot + QStringLiteral("/caelestia");
    m_caelestiaSchemeFile = m_caelestiaStateDir + QStringLiteral("/scheme.json");
    m_caelestiaWallDir = m_caelestiaStateDir + QStringLiteral("/wallpaper");

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_debounce, &QTimer::timeout, this, &Colours::reloadTheme);

    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() {
        setupWatchers();
        m_debounce.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        setupWatchers();
        m_debounce.start();
    });

    connect(&m_wallWatcher, &QFutureWatcher<qreal>::finished, this, [this]() {
        if (!m_wallWatcher.future().isResultReadyAt(0))
            return;
        const qreal lum = m_wallWatcher.result();
        if (lum >= 0.0) {
            m_computedWallLuminance = lum;
            saveSessionWallLuminance(lum);
            if (!qFuzzyCompare(m_wallLuminance + 1.0, lum + 1.0)) {
                m_wallLuminance = lum;
                emit wallLuminanceChanged();
                syncTPalette();
            }
        }
    });

    if (auto* hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, &Colours::reloadTheme);
    }

    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected()) {
        bus.connect(QStringLiteral("org.freedesktop.portal.Desktop"), QStringLiteral("/org/freedesktop/portal/desktop"),
            QStringLiteral("org.freedesktop.portal.Settings"), QStringLiteral("SettingChanged"), this,
            SLOT(onPortalSettingChanged(QString, QString, QDBusVariant)));
        queryPortalAppearance();
    }

    connect(Tokens::instance()->transparency(), &TransparencyTokens::changed, this, &Colours::syncTPalette);

    setupWatchers();
    reloadTheme();
}

Colours* Colours::instance() {
    static Colours s_instance;
    return &s_instance;
}

Colours* Colours::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    Colours* inst = instance();
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

void Colours::setupWatchers() {
    const QStringList watched = m_watcher.files() + m_watcher.directories();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);

    if (!isCaelestiaSession())
        return;

    if (QFileInfo::exists(m_caelestiaStateDir))
        m_watcher.addPath(m_caelestiaStateDir);
    if (QFileInfo::exists(m_caelestiaSchemeFile))
        m_watcher.addPath(m_caelestiaSchemeFile);
    if (QFileInfo::exists(m_caelestiaWallDir))
        m_watcher.addPath(m_caelestiaWallDir);
    const QString wallPathFile = m_caelestiaWallDir + QStringLiteral("/path.txt");
    if (QFileInfo::exists(wallPathFile))
        m_watcher.addPath(wallPathFile);
    const QString wallThumb = m_caelestiaWallDir + QStringLiteral("/thumbnail.jpg");
    if (QFileInfo::exists(wallThumb))
        m_watcher.addPath(wallThumb);
}

void Colours::queryPortalAppearance() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"), QStringLiteral("org.freedesktop.portal.Settings"),
        QStringLiteral("ReadAll"));
    call << QStringList{ QStringLiteral("org.freedesktop.appearance") };

    QDBusMessage reply = bus.call(call, QDBus::Block, 200);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return;

    const auto nsMap = qdbus_cast<PortalSettingsMap>(reply.arguments().at(0));
    const QVariantMap appMap = nsMap.value(QStringLiteral("org.freedesktop.appearance"));
    if (appMap.contains(QStringLiteral("color-scheme"))) {
        const uint cs = appMap.value(QStringLiteral("color-scheme")).toUInt();
        if (cs == 1 || cs == 2) {
            m_hasPortalColorScheme = true;
            m_portalLight = (cs == 2);
        }
    }
    if (appMap.contains(QStringLiteral("accent-color"))) {
        const QColor c = extractPortalAccent(appMap.value(QStringLiteral("accent-color")));
        if (c.isValid())
            m_portalAccent = c;
    }
}

void Colours::onPortalSettingChanged(const QString& ns, const QString& key, const QDBusVariant& value) {
    if (ns != QLatin1String("org.freedesktop.appearance"))
        return;
    bool changed = false;
    if (key == QLatin1String("color-scheme")) {
        const uint cs = value.variant().toUInt();
        if (cs == 1 || cs == 2) {
            m_hasPortalColorScheme = true;
            m_portalLight = (cs == 2);
            changed = true;
        }
    } else if (key == QLatin1String("accent-color")) {
        const QColor c = extractPortalAccent(value.variant());
        if (c.isValid()) {
            m_portalAccent = c;
            changed = true;
        }
    }
    if (changed && !m_caelestiaActive)
        reloadTheme();
}

void Colours::scheduleWallpaperAnalysis() {
    auto isStaticImagePath = [](const QString& p) {
        const QString low = p.toLower();
        return low.endsWith(QLatin1String(".png")) || low.endsWith(QLatin1String(".jpg")) ||
               low.endsWith(QLatin1String(".jpeg")) || low.endsWith(QLatin1String(".webp")) ||
               low.endsWith(QLatin1String(".bmp")) || low.endsWith(QLatin1String(".avif")) ||
               low.endsWith(QLatin1String(".gif"));
    };

    QString wallPath;
    bool explicitlyNonImage = false;
    QString nonImageKey;

    const QString pathTxt = m_caelestiaWallDir + QStringLiteral("/path.txt");
    QFile pathFile(pathTxt);
    if (pathFile.exists() && pathFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString rawPath = QString::fromUtf8(pathFile.readAll()).trimmed();
        if (!rawPath.isEmpty()) {
            if (isStaticImagePath(rawPath) && QFileInfo::exists(rawPath)) {
                wallPath = rawPath;
            } else {
                // Live wallpapers (e.g. .mp4/.webm/.mkv/.mov) make Caelestia's ImageAnalyser stay at luminance 0.0.
                // Do NOT fall back to thumbnail.jpg here, otherwise layer/bezel colours diverge from Caelestia.
                explicitlyNonImage = true;
                nonImageKey = QStringLiteral("nonimage:") + rawPath;
            }
        }
    }

    if (!explicitlyNonImage && wallPath.isEmpty()) {
        const QString current = m_caelestiaWallDir + QStringLiteral("/current");
        const QString thumb = m_caelestiaWallDir + QStringLiteral("/thumbnail.jpg");
        if (QFileInfo::exists(current)) {
            const QString target = QFileInfo(current).canonicalFilePath();
            if (isStaticImagePath(target)) {
                wallPath = target;
            } else if (!target.isEmpty()) {
                explicitlyNonImage = true;
                nonImageKey = QStringLiteral("nonimage:") + target;
            }
        } else if (QFileInfo::exists(thumb)) {
            wallPath = thumb;
        }
    }

    if (explicitlyNonImage) {
        m_lastWallKey = nonImageKey;
        // Match Caelestia's ImageAnalyser: keep the last computed static wallpaper luminance
        // for the active Quickshell session when switching to a live wallpaper (.mp4/.webm/etc.);
        // only default to 0.0 if no static wallpaper was analysed yet in this session.
        if (m_computedWallLuminance < 0.0) {
            qreal cachedLum = 0.0;
            const bool hasCached = loadSessionWallLuminance(&cachedLum);
            m_computedWallLuminance = hasCached ? cachedLum : 0.0;
            if (!qFuzzyCompare(m_wallLuminance + 1.0, m_computedWallLuminance + 1.0)) {
                m_wallLuminance = m_computedWallLuminance;
                emit wallLuminanceChanged();
                syncTPalette();
            }
        }
        return;
    }

    if (wallPath.isEmpty())
        return;

    const QFileInfo wallInfo(wallPath);
    QString canonical = wallInfo.canonicalFilePath();
    if (canonical.isEmpty())
        canonical = wallPath;
    const QString wallKey = canonical + QLatin1Char('|') +
        QString::number(wallInfo.lastModified().toMSecsSinceEpoch()) + QLatin1Char('|') +
        QString::number(wallInfo.size());
    if (wallKey == m_lastWallKey) {
        if (m_computedWallLuminance >= 0.0 && !qFuzzyCompare(m_wallLuminance + 1.0, m_computedWallLuminance + 1.0)) {
            m_wallLuminance = m_computedWallLuminance;
            emit wallLuminanceChanged();
            syncTPalette();
        }
        return;
    }
    m_lastWallKey = wallKey;
    m_lastWallPath = wallPath;
    if (m_wallWatcher.isRunning())
        return;
    m_wallWatcher.setFuture(QtConcurrent::run(computeImageLuminance, wallPath));
}

void Colours::setUseCaelestiaTheme(bool enabled) {
    if (enabled) {
        setThemeVariant(QStringLiteral("caelestia"));
        return;
    }
    if (m_themeVariant == QLatin1String("caelestia")) {
        setThemeVariant(QStringLiteral("tonalspot"));
        return;
    }
    if (m_useCaelestiaTheme) {
        m_useCaelestiaTheme = false;
        emit useCaelestiaThemeChanged();
        reloadTheme();
    }
}

void Colours::setThemeMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("light") || mode == QLatin1String("dark"))
                             ? mode
                             : QStringLiteral("system");
    if (m_themeMode == norm)
        return;
    m_themeMode = norm;
    emit themeModeChanged();
    reloadTheme();
}

void Colours::setThemeContrast(const QString& contrast) {
    const QString norm = normalizeM3ContrastName(contrast);
    if (m_themeContrast == norm)
        return;
    m_themeContrast = norm;
    emit themeContrastChanged();
    reloadTheme();
}

void Colours::setThemeVariant(const QString& variant) {
    m_hasThemeVariantOverride = true;
    const QString trimmed = variant.trimmed();
    const QString low = trimmed.toLower();
    QString norm;
    if (low == QLatin1String("system"))
        norm = QStringLiteral("system");
    else if (low == QLatin1String("caelestia"))
        norm = QStringLiteral("caelestia");
    else if (trimmed.startsWith(QLatin1String("plugin:")))
        norm = trimmed;
    else
        norm = normalizeM3VariantName(trimmed);
    const bool nextCaelestia = (norm == QLatin1String("caelestia"));
    const bool caelestiaFlagChanged = (m_useCaelestiaTheme != nextCaelestia);
    m_useCaelestiaTheme = nextCaelestia;
    if (m_themeVariant == norm) {
        if (caelestiaFlagChanged)
            emit useCaelestiaThemeChanged();
        if (trimmed.startsWith(QLatin1String("plugin:")) || caelestiaFlagChanged)
            reloadTheme();
        return;
    }
    m_themeVariant = norm;
    if (caelestiaFlagChanged)
        emit useCaelestiaThemeChanged();
    emit themeVariantChanged();
    reloadTheme();
}

void Colours::registerCustomPalette(const CustomPaletteDef& def) {
    if (def.id.isEmpty())
        return;
    for (int i = 0; i < m_customPalettes.size(); ++i) {
        if (m_customPalettes.at(i).id == def.id) {
            m_customPalettes[i] = def;
            m_cachedSwatchesKey.clear();
            refreshPaletteSwatchesCache();
            emit palettesChanged();
            if (m_themeVariant == def.id)
                reloadTheme();
            return;
        }
    }
    m_customPalettes.append(def);
    m_cachedSwatchesKey.clear();
    refreshPaletteSwatchesCache();
    emit palettesChanged();
    if (m_themeVariant == def.id)
        reloadTheme();
}

void Colours::clearCustomPalettes() {
    if (m_customPalettes.isEmpty())
        return;
    m_customPalettes.clear();
    m_cachedSwatchesKey.clear();
    refreshPaletteSwatchesCache();
    emit palettesChanged();
}

QVariantList Colours::availablePalettes() const {
    QVariantList out;
    if (m_caelestiaDetected) {
        out.append(QVariantMap{
            { QStringLiteral("id"), QStringLiteral("caelestia") },
            { QStringLiteral("nameKey"), QString() },
            { QStringLiteral("name"), QStringLiteral("Caelestia") },
            { QStringLiteral("icon"), QStringLiteral("palette") },
            { QStringLiteral("isPlugin"), false },
            { QStringLiteral("accentAware"), false },
        });
    }
    static const QList<QPair<QString, QString>> kBuiltins = {
        { QStringLiteral("tonalspot"), QStringLiteral("variant_tonalspot") },
        { QStringLiteral("neutral"), QStringLiteral("variant_neutral") },
        { QStringLiteral("vibrant"), QStringLiteral("variant_vibrant") },
        { QStringLiteral("expressive"), QStringLiteral("variant_expressive") },
        { QStringLiteral("rainbow"), QStringLiteral("variant_rainbow") },
        { QStringLiteral("fruitsalad"), QStringLiteral("variant_fruitsalad") },
        { QStringLiteral("monochrome"), QStringLiteral("variant_monochrome") },
        { QStringLiteral("fidelity"), QStringLiteral("variant_fidelity") },
        { QStringLiteral("content"), QStringLiteral("variant_content") },
        { QStringLiteral("cmf"), QStringLiteral("variant_cmf") },
    };
    for (const auto& pair : kBuiltins) {
        out.append(QVariantMap{
            { QStringLiteral("id"), pair.first },
            { QStringLiteral("nameKey"), pair.second },
            { QStringLiteral("name"), QString() },
            { QStringLiteral("icon"), QStringLiteral("palette") },
            { QStringLiteral("isPlugin"), false },
            { QStringLiteral("accentAware"), true },
        });
    }
    for (const CustomPaletteDef& cp : m_customPalettes) {
        out.append(QVariantMap{
            { QStringLiteral("id"), cp.id },
            { QStringLiteral("nameKey"), QString() },
            { QStringLiteral("name"), cp.name },
            { QStringLiteral("icon"), cp.accentAware ? QStringLiteral("color_lens") : QStringLiteral("palette") },
            { QStringLiteral("isPlugin"), true },
            { QStringLiteral("accentAware"), cp.accentAware },
        });
    }
    return out;
}

QVariantList Colours::paletteSwatches() const {
    return m_cachedSwatches;
}

void Colours::refreshPaletteSwatchesCache() {
    const QColor seed = m_lastEffectiveSeed.isValid() ? m_lastEffectiveSeed : QColor(QStringLiteral("#4285f4"));
    QString key = QString::number(seed.rgba(), 16) + QLatin1Char('|') +
        (m_light ? QLatin1Char('L') : QLatin1Char('D')) + QLatin1Char('|') + m_themeContrast +
        QLatin1Char('|') + (m_caelestiaDetected ? QLatin1Char('C') : QLatin1Char('n')) +
        QString::number(m_caelestiaSwatchPrimary.rgba(), 16) +
        QString::number(m_caelestiaSwatchSecondary.rgba(), 16) +
        QString::number(m_caelestiaSwatchTertiary.rgba(), 16);
    for (const CustomPaletteDef& cp : m_customPalettes) {
        key += QLatin1Char('|') + cp.id + QLatin1Char(':') + cp.name;
    }
    if (key == m_cachedSwatchesKey && !m_cachedSwatches.isEmpty())
        return;

    const double contrast = parseM3ContrastLevel(m_themeContrast);
    const bool isDark = !m_light;
    static const QList<QPair<QString, QString>> kBuiltins = {
        { QStringLiteral("tonalspot"), QStringLiteral("variant_tonalspot") },
        { QStringLiteral("neutral"), QStringLiteral("variant_neutral") },
        { QStringLiteral("vibrant"), QStringLiteral("variant_vibrant") },
        { QStringLiteral("expressive"), QStringLiteral("variant_expressive") },
        { QStringLiteral("rainbow"), QStringLiteral("variant_rainbow") },
        { QStringLiteral("fruitsalad"), QStringLiteral("variant_fruitsalad") },
        { QStringLiteral("monochrome"), QStringLiteral("variant_monochrome") },
        { QStringLiteral("fidelity"), QStringLiteral("variant_fidelity") },
        { QStringLiteral("content"), QStringLiteral("variant_content") },
        { QStringLiteral("cmf"), QStringLiteral("variant_cmf") },
    };
    QVariantList out;
    out.reserve((m_caelestiaDetected ? 1 : 0) + kBuiltins.size() + m_customPalettes.size());
    if (m_caelestiaDetected) {
        const QColor p = m_caelestiaSwatchPrimary.isValid() ? m_caelestiaSwatchPrimary : seed;
        const QColor s = m_caelestiaSwatchSecondary.isValid() ? m_caelestiaSwatchSecondary : p;
        const QColor t = m_caelestiaSwatchTertiary.isValid() ? m_caelestiaSwatchTertiary : s;
        const QColor onP = m_caelestiaSwatchOnPrimary.isValid() ? m_caelestiaSwatchOnPrimary : (isDark ? Qt::black : Qt::white);
        out.append(QVariantMap{
            { QStringLiteral("id"), QStringLiteral("caelestia") },
            { QStringLiteral("nameKey"), QString() },
            { QStringLiteral("name"), QStringLiteral("Caelestia") },
            { QStringLiteral("primary"), p },
            { QStringLiteral("secondary"), s },
            { QStringLiteral("tertiary"), t },
            { QStringLiteral("onPrimary"), onP },
            { QStringLiteral("isPlugin"), false },
            { QStringLiteral("accentAware"), false },
        });
    }
    for (const auto& pair : kBuiltins) {
        const M3SchemeColors gen = generateM3Scheme(seed, isDark, pair.first, contrast, false, false);
        const QColor p = gen.roles.value(QStringLiteral("primary"), seed);
        const QColor s = gen.roles.value(QStringLiteral("secondaryContainer"), p);
        const QColor t = gen.roles.value(QStringLiteral("tertiaryContainer"), s);
        const QColor onP = gen.roles.value(QStringLiteral("onPrimary"), isDark ? Qt::black : Qt::white);
        out.append(QVariantMap{
            { QStringLiteral("id"), pair.first },
            { QStringLiteral("nameKey"), pair.second },
            { QStringLiteral("name"), QString() },
            { QStringLiteral("primary"), p },
            { QStringLiteral("secondary"), s },
            { QStringLiteral("tertiary"), t },
            { QStringLiteral("onPrimary"), onP },
            { QStringLiteral("isPlugin"), false },
            { QStringLiteral("accentAware"), true },
        });
    }
    for (const CustomPaletteDef& cp : m_customPalettes) {
        const QHash<QString, QColor> roles = computeCustomPaletteRoles(cp, m_light, seed, contrast);
        const QColor p = roles.value(QStringLiteral("primary"), seed);
        const QColor s = roles.value(QStringLiteral("secondaryContainer"), p);
        const QColor t = roles.value(QStringLiteral("tertiaryContainer"), s);
        const QColor onP = roles.value(QStringLiteral("onPrimary"), isDark ? Qt::black : Qt::white);
        out.append(QVariantMap{
            { QStringLiteral("id"), cp.id },
            { QStringLiteral("nameKey"), QString() },
            { QStringLiteral("name"), cp.name },
            { QStringLiteral("primary"), p },
            { QStringLiteral("secondary"), s },
            { QStringLiteral("tertiary"), t },
            { QStringLiteral("onPrimary"), onP },
            { QStringLiteral("isPlugin"), true },
            { QStringLiteral("accentAware"), cp.accentAware },
        });
    }
    m_cachedSwatches = std::move(out);
    m_cachedSwatchesKey = key;
    emit paletteSwatchesChanged();
}

bool Colours::currentPaletteUsesAccent() const {
    if (m_themeVariant == QLatin1String("caelestia"))
        return false;
    if (m_themeVariant.startsWith(QLatin1String("plugin:"))) {
        for (const CustomPaletteDef& cp : m_customPalettes) {
            if (cp.id == m_themeVariant)
                return cp.accentAware;
        }
    }
    return true;
}

void Colours::setAppColorMode(const QString& mode) {
    const QString norm = (mode.trimmed().toLower() == QLatin1String("custom")) ? QStringLiteral("custom") : QStringLiteral("system");
    if (m_appColorMode == norm)
        return;
    m_appColorMode = norm;
    emit appColorChanged();
    reloadTheme();
}

void Colours::setCustomAccentHex(const QString& hex) {
    const QColor c = parseHexColor(hex);
    if (!c.isValid())
        return;
    const QString norm = c.name(QColor::HexRgb).toLower();
    if (m_customAccentHex == norm)
        return;
    m_customAccentHex = norm;
    emit appColorChanged();
    if (m_appColorMode == QLatin1String("custom"))
        reloadTheme();
}

QColor Colours::readCaelestiaScoreSeed() const {
    const QString thumbPath = m_caelestiaWallDir + QStringLiteral("/thumbnail.jpg");
    QFile thumb(thumbPath);
    if (!thumb.exists() || !thumb.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = thumb.readAll();
    if (bytes.isEmpty())
        return {};
    const QString hashHex = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    QString cacheHome = qEnvironmentVariable("XDG_CACHE_HOME");
    if (cacheHome.isEmpty())
        cacheHome = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (cacheHome.isEmpty())
        cacheHome = QDir::homePath() + QStringLiteral("/.cache");
    QFile sf(cacheHome + QStringLiteral("/caelestia/schemes/") + hashHex + QStringLiteral("/score.json"));
    if (!sf.exists() || !sf.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QString raw = QString::fromUtf8(sf.readAll()).trimmed();
    bool ok = false;
    uint32_t argb = 0;
    if (raw.startsWith(QLatin1Char('-'))) {
        const qlonglong signedVal = raw.toLongLong(&ok);
        argb = static_cast<uint32_t>(signedVal);
    } else {
        const qulonglong uVal = raw.toULongLong(&ok);
        argb = static_cast<uint32_t>(uVal);
    }
    if (!ok || argb == 0)
        return {};
    return QColor(static_cast<int>((argb >> 16) & 255u),
        static_cast<int>((argb >> 8) & 255u),
        static_cast<int>(argb & 255u));
}

QColor Colours::detectDesktopAccentColor() {
    const QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);

    // 1. KDE kdeglobals AccentColor / Selection
    const QString kdeGlobals = cfgHome + QStringLiteral("/kdeglobals");
    if (QFileInfo::exists(kdeGlobals)) {
        QSettings kde(kdeGlobals, QSettings::IniFormat);
        const QString genAccent = kde.value(QStringLiteral("General/AccentColor")).toString();
        const QColor c1 = parseIniColor(genAccent);
        if (c1.isValid() && c1.hslSaturationF() >= 0.05f)
            return c1;
        const QString selBg = kde.value(QStringLiteral("Colors:Selection/BackgroundNormal")).toString();
        const QColor c2 = parseIniColor(selBg);
        if (c2.isValid() && c2.hslSaturationF() >= 0.05f)
            return c2;
    }

    // 2. GTK4 / GTK3 gtk.css accent color variables
    const QStringList gtkPaths = {
        cfgHome + QStringLiteral("/gtk-4.0/gtk.css"),
        cfgHome + QStringLiteral("/gtk-3.0/gtk.css"),
    };
    const QStringList gtkVars = {
        QStringLiteral("accent_bg_color"),
        QStringLiteral("accent_color"),
        QStringLiteral("theme_selected_bg_color"),
    };
    for (const QString& gp : gtkPaths) {
        const QColor c = parseGtkDefineColor(gp, gtkVars);
        if (c.isValid() && c.hslSaturationF() >= 0.05f)
            return c;
    }

    // 3. Qt platform QPalette Accent / Highlight
    const QPalette pal = QGuiApplication::palette();
    const QColor qtAccent = pal.color(QPalette::Accent);
    if (qtAccent.isValid() && qtAccent.hslSaturationF() >= 0.05f)
        return qtAccent;
    const QColor qtHighlight = pal.color(QPalette::Highlight);
    if (qtHighlight.isValid() && qtHighlight.hslSaturationF() >= 0.05f)
        return qtHighlight;

    return {};
}

QColor Colours::resolveActiveSeed(bool hasSchemeFile, const QColor& caelestiaSeed,
    const QColor& desktopAccent, const QString& effectiveVariant) const {
    QColor seed;
    const bool useCustom = (m_appColorMode == QLatin1String("custom")) || !m_systemAccentAvailable;
    if (useCustom)
        seed = parseHexColor(m_customAccentHex);
    if (!seed.isValid() && m_appColorMode != QLatin1String("custom")) {
        if (hasSchemeFile) {
            seed = readCaelestiaScoreSeed();
            if (!seed.isValid())
                seed = caelestiaSeed;
        }
        if (!seed.isValid())
            seed = m_portalAccent;
        if (!seed.isValid() || (effectiveVariant != QLatin1String("monochrome") && seed.hslSaturationF() < 0.04f))
            seed = desktopAccent;
    }
    if (!seed.isValid())
        seed = QColor(QStringLiteral("#4285f4"));
    return seed;
}

void Colours::reloadTheme() {
    const bool prevLight = m_light;

    QColor caelestiaSeed;
    QString caelestiaMode;
    QString caelestiaVariant;
    QString caelestiaFlavour;
    const bool hasSchemeFile = tryLoadCaelestiaScheme(&caelestiaSeed, &caelestiaMode, &caelestiaVariant,
        &caelestiaFlavour, false);
    m_caelestiaDetected = hasSchemeFile;

    const QColor desktopAccent = detectDesktopAccentColor();
    m_systemAccentAvailable = hasSchemeFile || m_portalAccent.isValid() || desktopAccent.isValid();

    const bool useRawCaelestia = hasSchemeFile && (m_themeVariant == QLatin1String("caelestia"));

    if (useRawCaelestia) {
        tryLoadCaelestiaScheme(&caelestiaSeed, &caelestiaMode, &caelestiaVariant, &caelestiaFlavour, true);
        m_lastEffectiveSeed = resolveActiveSeed(hasSchemeFile, caelestiaSeed, desktopAccent, caelestiaVariant);
        m_caelestiaActive = true;
        scheduleWallpaperAnalysis();
    } else {
        m_caelestiaActive = false;

        bool targetLight = false;
        if (m_themeMode == QLatin1String("light")) {
            targetLight = true;
        } else if (m_themeMode == QLatin1String("dark")) {
            targetLight = false;
        } else if (hasSchemeFile && !caelestiaMode.isEmpty()) {
            targetLight = (caelestiaMode == QLatin1String("light"));
        } else if (m_hasPortalColorScheme) {
            targetLight = m_portalLight;
        } else if (const auto* hints = QGuiApplication::styleHints();
                   hints && hints->colorScheme() != Qt::ColorScheme::Unknown) {
            targetLight = (hints->colorScheme() == Qt::ColorScheme::Light);
        } else {
            const QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
            QSettings gtk4(cfgHome + QStringLiteral("/gtk-4.0/settings.ini"), QSettings::IniFormat);
            const QString preferDark = gtk4.value(QStringLiteral("Settings/gtk-application-prefer-dark-theme")).toString().toLower();
            if (preferDark == QLatin1String("true") || preferDark == QLatin1String("1"))
                targetLight = false;
            else if (preferDark == QLatin1String("false") || preferDark == QLatin1String("0"))
                targetLight = true;
            else {
                const QPalette pal = QGuiApplication::palette();
                targetLight = (pal.color(QPalette::Window).lightnessF() > 0.5f);
            }
        }

        const CustomPaletteDef* matchedCustom = nullptr;
        if (m_themeVariant.startsWith(QLatin1String("plugin:"))) {
            for (const CustomPaletteDef& cp : m_customPalettes) {
                if (cp.id == m_themeVariant) {
                    matchedCustom = &cp;
                    break;
                }
            }
        }

        const QString effectiveVariant = (m_themeVariant == QLatin1String("system") || m_themeVariant == QLatin1String("caelestia") || matchedCustom)
            ? QStringLiteral("tonalspot")
            : normalizeM3VariantName(m_themeVariant);

        const QColor seed = resolveActiveSeed(hasSchemeFile, caelestiaSeed, desktopAccent, effectiveVariant);
        m_lastEffectiveSeed = seed;

        const double contrastLevel = parseM3ContrastLevel(m_themeContrast);
        if (matchedCustom)
            applyCustomPalette(*matchedCustom, targetLight, seed, contrastLevel);
        else
            applyGeneratedM3Palette(seed, targetLight, effectiveVariant, contrastLevel, false, false);
        if (hasSchemeFile)
            scheduleWallpaperAnalysis();
    }

    syncTPaletteImpl(false);
    syncUiRoles();
    refreshPaletteSwatchesCache();
    m_palette->notifyAllChanged();

    if (m_light != prevLight)
        emit lightChanged();
    emit schemeReloaded();
}

void Colours::applyGeneratedM3Palette(const QColor& seedAccent, bool light, const QString& variant,
    double contrastLevel, bool hardFlavour, bool caelestiaLegacy) {
    m_light = light;
    const qreal fallbackLum = 0.0;
    m_wallLuminance = (m_computedWallLuminance >= 0.0) ? m_computedWallLuminance : fallbackLum;

    const M3SchemeColors generated = generateM3Scheme(seedAccent, !light, variant, contrastLevel, hardFlavour, caelestiaLegacy);
    writeRoleMapToPalette(m_palette, generated.roles);
}

QHash<QString, QColor> Colours::computeCustomPaletteRoles(const CustomPaletteDef& def, bool light,
    const QColor& seedAccent, double contrastLevel) const {
    const QHash<QString, QColor>& srcRoles = light
        ? (def.lightRoles.isEmpty() ? def.darkRoles : def.lightRoles)
        : (def.darkRoles.isEmpty() ? def.lightRoles : def.darkRoles);

    QColor effectiveSeed = seedAccent;
    if (!def.accentAware) {
        const QColor p = srcRoles.value(QStringLiteral("primary"));
        if (p.isValid())
            effectiveSeed = p;
    }

    QHash<QString, QColor> merged = generateM3Scheme(effectiveSeed, !light, QStringLiteral("tonalspot"),
        contrastLevel, false, false).roles;

    auto mix = [](const QColor& a, const QColor& b, qreal t) {
        return QColor::fromRgbF(
            a.redF() + (b.redF() - a.redF()) * t,
            a.greenF() + (b.greenF() - a.greenF()) * t,
            a.blueF() + (b.blueF() - a.blueF()) * t,
            1.0);
    };

    const QColor baseSurf = srcRoles.value(QStringLiteral("surface"), srcRoles.value(QStringLiteral("background")));
    const QColor onSurf = srcRoles.value(QStringLiteral("onSurface"),
        srcRoles.value(QStringLiteral("onBackground"), light ? QColor(QStringLiteral("#1c1b1f")) : QColor(QStringLiteral("#e6e1e5"))));

    if (baseSurf.isValid()) {
        merged.insert(QStringLiteral("background"), baseSurf);
        merged.insert(QStringLiteral("surface"), baseSurf);
        merged.insert(QStringLiteral("onBackground"), onSurf);
        merged.insert(QStringLiteral("onSurface"), onSurf);
        const QColor target = light ? QColor(QStringLiteral("#000000")) : QColor(QStringLiteral("#ffffff"));
        merged.insert(QStringLiteral("surfaceContainerLowest"), mix(baseSurf, light ? Qt::white : Qt::black, 0.04));
        merged.insert(QStringLiteral("surfaceContainerLow"), mix(baseSurf, target, light ? 0.03 : 0.04));
        merged.insert(QStringLiteral("surfaceContainer"), mix(baseSurf, target, light ? 0.06 : 0.08));
        merged.insert(QStringLiteral("surfaceContainerHigh"), mix(baseSurf, target, light ? 0.09 : 0.12));
        merged.insert(QStringLiteral("surfaceContainerHighest"), mix(baseSurf, target, light ? 0.12 : 0.17));
        merged.insert(QStringLiteral("surfaceVariant"), mix(baseSurf, onSurf, 0.12));
        merged.insert(QStringLiteral("onSurfaceVariant"), mix(onSurf, baseSurf, 0.30));
        merged.insert(QStringLiteral("outline"), mix(onSurf, baseSurf, 0.50));
        merged.insert(QStringLiteral("outlineVariant"), mix(onSurf, baseSurf, 0.72));
    }

    // Apply all explicitly provided roles from the plugin
    for (auto it = srcRoles.constBegin(); it != srcRoles.constEnd(); ++it) {
        if (!it.value().isValid())
            continue;
        if (def.accentAware && (it.key() == QLatin1String("primary") || it.key() == QLatin1String("onPrimary") ||
                                it.key() == QLatin1String("primaryContainer") || it.key() == QLatin1String("onPrimaryContainer"))) {
            // In accentAware mode, keep user's accent unless plugin explicitly wants to override
        }
        merged.insert(it.key(), it.value());
    }

    // Auto-derive on* colors if the primary/secondary/tertiary/error was set without its on* pair
    auto ensureOn = [&](const QString& role, const QString& onRole) {
        if (srcRoles.contains(role) && !srcRoles.contains(onRole))
            merged.insert(onRole, on(srcRoles.value(role)));
    };
    ensureOn(QStringLiteral("primary"), QStringLiteral("onPrimary"));
    ensureOn(QStringLiteral("primaryContainer"), QStringLiteral("onPrimaryContainer"));
    ensureOn(QStringLiteral("secondary"), QStringLiteral("onSecondary"));
    ensureOn(QStringLiteral("secondaryContainer"), QStringLiteral("onSecondaryContainer"));
    ensureOn(QStringLiteral("tertiary"), QStringLiteral("onTertiary"));
    ensureOn(QStringLiteral("tertiaryContainer"), QStringLiteral("onTertiaryContainer"));
    ensureOn(QStringLiteral("error"), QStringLiteral("onError"));
    ensureOn(QStringLiteral("errorContainer"), QStringLiteral("onErrorContainer"));

    return merged;
}

void Colours::applyCustomPalette(const CustomPaletteDef& def, bool light, const QColor& seedAccent,
    double contrastLevel) {
    m_light = light;
    const qreal fallbackLum = 0.0;
    m_wallLuminance = (m_computedWallLuminance >= 0.0) ? m_computedWallLuminance : fallbackLum;

    writeRoleMapToPalette(m_palette, computeCustomPaletteRoles(def, light, seedAccent, contrastLevel));
}

bool Colours::tryLoadCaelestiaScheme(QColor* outPrimarySeed, QString* outMode,
    QString* outVariant, QString* outFlavour, bool applyFull) {
    if (!isCaelestiaSession())
        return false;
    QFile file(m_caelestiaSchemeFile);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return false;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return false;

    const QJsonObject root = doc.object();
    const QJsonObject cols = root.value(QStringLiteral("colours")).toObject();
    if (cols.isEmpty())
        return false;

    const QString mode = root.value(QStringLiteral("mode")).toString().toLower();
    const QString variant = normalizeM3VariantName(root.value(QStringLiteral("variant")).toString());
    const QString flavour = root.value(QStringLiteral("flavour")).toString().toLower();
    const bool isLight = (mode == QLatin1String("light"));

    QColor seed = parseHexColor(cols.value(QStringLiteral("primary_paletteKeyColor")).toString());
    if (!seed.isValid())
        seed = parseHexColor(cols.value(QStringLiteral("primaryPaletteKeyColor")).toString());
    if (!seed.isValid())
        seed = parseHexColor(cols.value(QStringLiteral("primary")).toString());

    if (outPrimarySeed)
        *outPrimarySeed = seed;
    if (outMode)
        *outMode = isLight ? QStringLiteral("light") : QStringLiteral("dark");
    if (outVariant)
        *outVariant = variant;
    if (outFlavour)
        *outFlavour = flavour;

    QColor swP = parseHexColor(cols.value(QStringLiteral("primary")).toString());
    QColor swS = parseHexColor(cols.value(QStringLiteral("secondaryContainer")).toString());
    QColor swT = parseHexColor(cols.value(QStringLiteral("tertiaryContainer")).toString());
    QColor swOnP = parseHexColor(cols.value(QStringLiteral("onPrimary")).toString());
    if (!swP.isValid() || !swS.isValid() || !swT.isValid() || !swOnP.isValid()) {
        const M3SchemeColors gen = generateM3Scheme(seed.isValid() ? seed : QColor(QStringLiteral("#e08b4f")),
            !isLight, variant, 0.0, flavour == QLatin1String("hard"), true);
        if (!swP.isValid())
            swP = gen.roles.value(QStringLiteral("primary"));
        if (!swS.isValid())
            swS = gen.roles.value(QStringLiteral("secondaryContainer"), swP);
        if (!swT.isValid())
            swT = gen.roles.value(QStringLiteral("tertiaryContainer"), swS);
        if (!swOnP.isValid())
            swOnP = gen.roles.value(QStringLiteral("onPrimary"), isLight ? Qt::white : Qt::black);
    }
    m_caelestiaSwatchPrimary = swP;
    m_caelestiaSwatchSecondary = swS;
    m_caelestiaSwatchTertiary = swT;
    m_caelestiaSwatchOnPrimary = swOnP;

    if (!applyFull)
        return true;

    applyGeneratedM3Palette(seed.isValid() ? seed : QColor(QStringLiteral("#e08b4f")), isLight, variant,
        0.0, flavour == QLatin1String("hard"), true);

    const QMetaObject* meta = m_palette->metaObject();
    for (auto it = cols.constBegin(); it != cols.constEnd(); ++it) {
        QString key = it.key();
        if (key == QLatin1String("primaryPaletteKeyColor"))
            key = QStringLiteral("primary_paletteKeyColor");
        else if (key == QLatin1String("secondaryPaletteKeyColor"))
            key = QStringLiteral("secondary_paletteKeyColor");
        else if (key == QLatin1String("tertiaryPaletteKeyColor"))
            key = QStringLiteral("tertiary_paletteKeyColor");
        else if (key == QLatin1String("neutralPaletteKeyColor"))
            key = QStringLiteral("neutral_paletteKeyColor");
        else if (key == QLatin1String("neutralVariantPaletteKeyColor"))
            key = QStringLiteral("neutral_variant_paletteKeyColor");

        const QByteArray propName = (QStringLiteral("m3") + key).toUtf8();
        const int idx = meta->indexOfProperty(propName.constData());
        if (idx >= 0) {
            const QColor col = parseHexColor(it.value().toString());
            if (col.isValid())
                meta->property(idx).write(m_palette, col);
        }
    }

    return true;
}

void Colours::syncTPalette() {
    syncTPaletteImpl(true);
}

void Colours::syncTPaletteImpl(bool notifyBase) {
    const QMetaObject* meta = m_palette->metaObject();
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        const QMetaProperty prop = meta->property(i);
        const QColor baseColor = prop.read(m_palette).value<QColor>();
        const QByteArray name(prop.name());
        const bool isBaseLayer = (name == "m3background" || name == "m3surface" || name == "m3surfaceDim" ||
                                  name == "m3surfaceBright" || name == "m3surfaceVariant" || name == "m3inverseSurface");
        const QColor layered = layer(baseColor, isBaseLayer ? 0 : 1);
        prop.write(m_tPalette, layered);
    }
    m_tPalette->notifyAllChanged();
    syncUiRoles();
    if (notifyBase)
        m_palette->notifyAllChanged();
}

void Colours::syncUiRoles() {
    QColor softErrBg = m_palette->m3error();
    softErrBg.setAlphaF(m_light ? 0.12f : 0.16f);

    if (m_caelestiaActive) {
        // Strict legacy Caelestia role mapping (1:1 with previous nest/Nexus appearance)
        m_ui->set_canvasBg(m_tPalette->m3surface());
        m_ui->set_frameBg(m_tPalette->m3surfaceContainerLow());
        m_ui->set_addressBg(m_tPalette->m3surfaceContainerLow());
        m_ui->set_tabInactiveBg(layer(m_palette->m3surfaceContainerHigh(), 2));
        m_ui->set_contentCardBg(m_tPalette->m3surfaceContainer());
        m_ui->set_fileItemBg(m_tPalette->m3surfaceContainer());
        m_ui->set_popoverBg(m_palette->m3surfaceContainerLow());
        m_ui->set_sidebarCardBg(layer(m_palette->m3surfaceContainerHigh(), 2));
        m_ui->set_sidebarCardHoverBg(m_tPalette->m3surfaceContainer());
        m_ui->set_sidebarCardSelectedBg(m_palette->m3secondaryContainer());
        m_ui->set_sidebarIconBg(m_palette->m3secondaryContainer());
        m_ui->set_sidebarIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_sidebarIconSelectedBg(m_palette->m3primary());
        m_ui->set_sidebarIconSelectedFg(m_palette->m3onPrimary());
        m_ui->set_bookmarkIconBg(m_palette->m3secondaryContainer());
        m_ui->set_bookmarkIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_settingsBtnIconBg(m_palette->m3secondaryContainer());
        m_ui->set_settingsBtnIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_trashBadgeBg(m_palette->m3secondaryContainer());
        m_ui->set_trashBadgeFg(m_palette->m3onSecondaryContainer());
        m_ui->set_driveNormalIconBg(m_palette->m3secondaryContainer());
        m_ui->set_driveNormalIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_driveEncryptedIconBg(m_palette->m3tertiaryContainer());
        m_ui->set_driveEncryptedIconFg(m_palette->m3onTertiaryContainer());
        m_ui->set_mediaPlayingTabIcon(m_palette->m3primary());
        m_ui->set_treeExpandedAccent(m_palette->m3primary());
        m_ui->set_searchHighlight(m_palette->m3primary());
        m_ui->set_dirtyBadgeBg(m_palette->m3secondaryContainer());
        m_ui->set_dirtyBadgeFg(m_palette->m3onSecondaryContainer());
        m_ui->set_archiveIconBg(m_palette->m3secondaryContainer());
        m_ui->set_archiveIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_trashIconBg(m_palette->m3secondaryContainer());
        m_ui->set_trashIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_clipboardIconBg(m_palette->m3secondaryContainer());
        m_ui->set_clipboardIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_clipboardCopyIconBg(m_palette->m3secondaryContainer());
        m_ui->set_clipboardCopyIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_clipboardCutIconBg(m_palette->m3secondaryContainer());
        m_ui->set_clipboardCutIconFg(m_palette->m3onSecondaryContainer());
        QColor mediaToggleBg = m_palette->m3secondaryContainer();
        mediaToggleBg.setAlphaF(0.72f);
        m_ui->set_mediaToggleActiveBg(mediaToggleBg);
        m_ui->set_mediaToggleActiveFg(m_palette->m3primary());
        m_ui->set_newTabBtnBg(QColor(Qt::transparent));
        m_ui->set_newTabBtnFg(m_palette->m3onSurfaceVariant());
        m_ui->set_storageBarFill(m_palette->m3primary());
        m_ui->set_listSortActive(m_palette->m3primary());
        m_ui->set_mediaCounterBg(m_palette->m3secondaryContainer());
        m_ui->set_mediaCounterFg(m_palette->m3onSecondaryContainer());
        m_ui->set_audioSpectrumColor(m_palette->m3primary());
        m_ui->set_mediaAccent(m_palette->m3primary());
        m_ui->set_settingsCat0Bg(m_palette->m3secondaryContainer());
        m_ui->set_settingsCat0Fg(m_palette->m3onSecondaryContainer());
        m_ui->set_settingsCat1Bg(m_palette->m3secondaryContainer());
        m_ui->set_settingsCat1Fg(m_palette->m3onSecondaryContainer());
        m_ui->set_settingsCat2Bg(m_palette->m3secondaryContainer());
        m_ui->set_settingsCat2Fg(m_palette->m3onSecondaryContainer());
        m_ui->set_viewModeListBg(m_palette->m3secondaryContainer());
        m_ui->set_viewModeListFg(m_palette->m3onSecondaryContainer());
        m_ui->set_destructiveBg(softErrBg);
        m_ui->set_destructiveFg(m_palette->m3error());
        m_ui->set_switchUncheckedTrack(layer(m_palette->m3surfaceContainerHighest(), 1));
        m_ui->set_switchUncheckedBorder(QColor(Qt::transparent));
        m_ui->set_switchUncheckedThumb(layer(m_palette->m3outline(), 2));
    } else {
        // Caelestia surface/container/button hierarchy + Material 3 Expressive 3rd-branch (tertiary) accents
        m_ui->set_canvasBg(m_tPalette->m3surface());
        m_ui->set_frameBg(m_tPalette->m3surfaceContainerLow());
        m_ui->set_addressBg(m_tPalette->m3surfaceContainerLow());
        m_ui->set_tabInactiveBg(layer(m_palette->m3surfaceContainerHigh(), 2));
        m_ui->set_contentCardBg(m_tPalette->m3surfaceContainer());
        m_ui->set_fileItemBg(m_tPalette->m3surfaceContainer());
        m_ui->set_popoverBg(m_palette->m3surfaceContainerLow());
        m_ui->set_sidebarCardBg(layer(m_palette->m3surfaceContainerHigh(), 2));
        m_ui->set_sidebarCardHoverBg(m_tPalette->m3surfaceContainer());
        m_ui->set_sidebarCardSelectedBg(m_palette->m3secondaryContainer());
        m_ui->set_sidebarIconBg(m_palette->m3secondaryContainer());
        m_ui->set_sidebarIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_sidebarIconSelectedBg(m_palette->m3primary());
        m_ui->set_sidebarIconSelectedFg(m_palette->m3onPrimary());
        m_ui->set_bookmarkIconBg(m_palette->m3tertiaryContainer());
        m_ui->set_bookmarkIconFg(m_palette->m3onTertiaryContainer());
        m_ui->set_settingsBtnIconBg(m_palette->m3secondaryContainer());
        m_ui->set_settingsBtnIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_trashBadgeBg(m_palette->m3secondaryContainer());
        m_ui->set_trashBadgeFg(m_palette->m3onSecondaryContainer());
        m_ui->set_driveNormalIconBg(m_palette->m3secondaryContainer());
        m_ui->set_driveNormalIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_driveEncryptedIconBg(m_palette->m3tertiaryContainer());
        m_ui->set_driveEncryptedIconFg(m_palette->m3onTertiaryContainer());
        m_ui->set_mediaPlayingTabIcon(m_palette->m3primary());
        m_ui->set_treeExpandedAccent(m_palette->m3tertiary());
        m_ui->set_searchHighlight(m_palette->m3tertiary());
        m_ui->set_dirtyBadgeBg(m_palette->m3tertiaryContainer());
        m_ui->set_dirtyBadgeFg(m_palette->m3onTertiaryContainer());
        m_ui->set_archiveIconBg(m_palette->m3tertiaryContainer());
        m_ui->set_archiveIconFg(m_palette->m3onTertiaryContainer());
        m_ui->set_trashIconBg(m_palette->m3secondaryContainer());
        m_ui->set_trashIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_clipboardIconBg(m_palette->m3secondaryContainer());
        m_ui->set_clipboardIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_clipboardCopyIconBg(m_palette->m3secondaryContainer());
        m_ui->set_clipboardCopyIconFg(m_palette->m3onSecondaryContainer());
        m_ui->set_clipboardCutIconBg(m_palette->m3tertiaryContainer());
        m_ui->set_clipboardCutIconFg(m_palette->m3onTertiaryContainer());
        m_ui->set_mediaToggleActiveBg(m_palette->m3tertiaryContainer());
        m_ui->set_mediaToggleActiveFg(m_palette->m3onTertiaryContainer());
        m_ui->set_newTabBtnBg(QColor(Qt::transparent));
        m_ui->set_newTabBtnFg(m_palette->m3onSurfaceVariant());
        m_ui->set_storageBarFill(m_palette->m3primary());
        m_ui->set_listSortActive(m_palette->m3primary());
        m_ui->set_mediaCounterBg(m_palette->m3tertiaryContainer());
        m_ui->set_mediaCounterFg(m_palette->m3onTertiaryContainer());
        const QColor tc = m_palette->m3tertiaryContainer();
        const QColor richTertiary = (!m_light && tc.lightnessF() >= 0.42f) ? tc : m_palette->m3tertiary();
        m_ui->set_audioSpectrumColor(richTertiary);
        m_ui->set_mediaAccent(richTertiary);
        m_ui->set_settingsCat0Bg(m_palette->m3secondaryContainer());
        m_ui->set_settingsCat0Fg(m_palette->m3onSecondaryContainer());
        m_ui->set_settingsCat1Bg(m_palette->m3secondaryContainer());
        m_ui->set_settingsCat1Fg(m_palette->m3onSecondaryContainer());
        m_ui->set_settingsCat2Bg(m_palette->m3secondaryContainer());
        m_ui->set_settingsCat2Fg(m_palette->m3onSecondaryContainer());
        m_ui->set_viewModeListBg(m_palette->m3secondaryContainer());
        m_ui->set_viewModeListFg(m_palette->m3onSecondaryContainer());
        m_ui->set_destructiveBg(softErrBg);
        m_ui->set_destructiveFg(m_palette->m3error());
        m_ui->set_switchUncheckedTrack(layer(m_palette->m3surfaceContainerHighest(), 1));
        m_ui->set_switchUncheckedBorder(QColor(Qt::transparent));
        m_ui->set_switchUncheckedThumb(layer(m_palette->m3outline(), 2));
    }
    m_ui->notifyAllChanged();
}

qreal Colours::getLuminance(const QColor& c) {
    if (c.redF() == 0.0 && c.greenF() == 0.0 && c.blueF() == 0.0)
        return 0.0;
    return std::sqrt(0.299 * std::pow(c.redF(), 2) + 0.587 * std::pow(c.greenF(), 2) + 0.114 * std::pow(c.blueF(), 2));
}

QColor Colours::alterColour(const QColor& c, qreal a, int layerIdx) const {
    const qreal luminance = getLuminance(c);
    if (luminance <= 0.0001)
        return QColor::fromRgbF(c.redF(), c.greenF(), c.blueF(), a);

    const auto* tr = Tokens::instance()->transparency();
    const qreal baseAlpha = clamp(tr->base() - (m_light ? 0.1 : 0.0), 0.0, 1.0);
    const qreal wallLum = m_caelestiaActive ? m_wallLuminance : 0.0;
    const qreal offset = (!m_light || layerIdx == 1 ? 1.0 : -layerIdx / 2.0) * (m_light ? 0.2 : 0.3) *
                         (1.0 - baseAlpha) * (1.0 + wallLum * (m_light ? (layerIdx == 1 ? 3.0 : 1.0) : 2.5));
    const qreal scale = (luminance + offset) / luminance;
    return QColor::fromRgbF(clamp(c.redF() * scale, 0.0, 1.0), clamp(c.greenF() * scale, 0.0, 1.0),
        clamp(c.blueF() * scale, 0.0, 1.0), a);
}

QColor Colours::layer(const QColor& c, int layerIdx) const {
    const auto* tr = Tokens::instance()->transparency();
    if (!tr->enabled())
        return c;

    const qreal baseAlpha = clamp(tr->base() - (m_light ? 0.1 : 0.0), 0.0, 1.0);
    const qreal layerAlpha = clamp(tr->layers(), 0.0, 1.0);
    if (layerIdx == 0)
        return QColor::fromRgbF(c.redF(), c.greenF(), c.blueF(), baseAlpha);
    return alterColour(c, layerAlpha, layerIdx);
}

QColor Colours::on(const QColor& c) const {
    const float hue = std::max(0.0f, c.hslHueF());
    if (c.lightnessF() < 0.5f)
        return QColor::fromHslF(hue, c.hslSaturationF(), 0.9f, 1.0f);
    return QColor::fromHslF(hue, c.hslSaturationF(), 0.1f, 1.0f);
}

qreal Colours::clamp(qreal v, qreal lo, qreal hi) {
    return std::clamp(v, lo, hi);
}

} // namespace nest::theme
