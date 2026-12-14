#include "thumbnailprovider.hpp"

#include <qcryptographichash.h>
#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qicon.h>
#include <qimagereader.h>
#include <qmetaobject.h>
#include <qmimedatabase.h>
#include <qpainter.h>
#include <qpalette.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qrunnable.h>
#include <qset.h>
#include <qsettings.h>
#include <qstandardpaths.h>
#include <qsvgrenderer.h>
#include <qtemporaryfile.h>
#include <qthread.h>
#include <qurl.h>
#include <qurlquery.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>

#include "pluginmanager.hpp"
#include "theme/m3color.hpp"

#ifdef NEST_HAS_TAGLIB
#include <attachedpictureframe.h>
#include <flacfile.h>
#include <id3v2tag.h>
#include <mp4file.h>
#include <mp4tag.h>
#include <mpegfile.h>
#include <oggfile.h>
#include <opusfile.h>
#include <vorbisfile.h>
#include <xiphcomment.h>
#endif

namespace nest::core {

namespace {

QImage extractAudioCoverArt(const QString& path, const QString& suffix) {
    QImage cover;
#ifdef NEST_HAS_TAGLIB
    const QByteArray native = QFile::encodeName(path);
    const QString ext = suffix.toLower();

    auto loadBytes = [&cover](const TagLib::ByteVector& bv) {
        if (!bv.isEmpty())
            cover.loadFromData(reinterpret_cast<const uchar*>(bv.data()), static_cast<int>(bv.size()));
    };

    if (ext == QLatin1String("mp3")) {
        TagLib::MPEG::File f(native.constData());
        if (f.isValid() && f.ID3v2Tag()) {
            const auto frames = f.ID3v2Tag()->frameListMap()["APIC"];
            if (!frames.isEmpty()) {
                if (auto* pic = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frames.front()))
                    loadBytes(pic->picture());
            }
        }
    } else if (ext == QLatin1String("flac")) {
        TagLib::FLAC::File f(native.constData());
        if (f.isValid()) {
            const auto pics = f.pictureList();
            if (!pics.isEmpty())
                loadBytes(pics.front()->data());
        }
    } else if (ext == QLatin1String("m4a") || ext == QLatin1String("mp4") || ext == QLatin1String("aac") ||
               ext == QLatin1String("alac")) {
        TagLib::MP4::File f(native.constData());
        if (f.isValid() && f.tag()) {
            const auto& map = f.tag()->itemMap();
            if (map.contains("covr")) {
                const auto covList = map["covr"].toCoverArtList();
                if (!covList.isEmpty())
                    loadBytes(covList.front().data());
            }
        }
    } else if (ext == QLatin1String("ogg") || ext == QLatin1String("oga")) {
        TagLib::Ogg::Vorbis::File f(native.constData());
        if (f.isValid() && f.tag()) {
            const auto pics = f.tag()->pictureList();
            if (!pics.isEmpty())
                loadBytes(pics.front()->data());
        }
    } else if (ext == QLatin1String("opus")) {
        TagLib::Ogg::Opus::File f(native.constData());
        if (f.isValid() && f.tag()) {
            const auto pics = f.tag()->pictureList();
            if (!pics.isEmpty())
                loadBytes(pics.front()->data());
        }
    }
#endif
    if (!cover.isNull())
        return cover;

    const QString ff = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (!ff.isEmpty()) {
        QProcess proc;
        proc.start(ff, { QStringLiteral("-v"), QStringLiteral("quiet"), QStringLiteral("-i"), path,
                           QStringLiteral("-an"), QStringLiteral("-vcodec"), QStringLiteral("png"),
                           QStringLiteral("-frames:v"), QStringLiteral("1"),
                           QStringLiteral("-f"), QStringLiteral("image2pipe"), QStringLiteral("-") });
        if (proc.waitForFinished(1500) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
            const QByteArray bytes = proc.readAllStandardOutput();
            if (!bytes.isEmpty())
                cover.loadFromData(bytes, "PNG");
        }
    }
    return cover;
}

QString readGtkIniIconTheme(const QString& iniPath) {
    QFile f(iniPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QLatin1String("gtk-icon-theme-name"))) {
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq > 0)
                return line.mid(eq + 1).trimmed().remove(QLatin1Char('"')).remove(QLatin1Char('\''));
        }
    }
    return {};
}

QString readGsettingsKey(const QString& schema, const QString& key) {
    const QString exe = QStandardPaths::findExecutable(QStringLiteral("gsettings"));
    if (exe.isEmpty())
        return {};
    QProcess proc;
    proc.start(exe, { QStringLiteral("get"), schema, key });
    if (proc.waitForFinished(250) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
        QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
        out.remove(QLatin1Char('\'')).remove(QLatin1Char('"'));
        return out;
    }
    return {};
}

QString readXfconfIconTheme() {
    const QString exe = QStandardPaths::findExecutable(QStringLiteral("xfconf-query"));
    if (exe.isEmpty())
        return {};
    QProcess proc;
    proc.start(exe, { QStringLiteral("-c"), QStringLiteral("xsettings"),
                       QStringLiteral("-p"), QStringLiteral("/Net/IconThemeName") });
    if (proc.waitForFinished(250) && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0)
        return QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    return {};
}

QString readKdeIconTheme(const QString& cfgHome) {
    const QString kdeGlobals = cfgHome + QStringLiteral("/kdeglobals");
    if (!QFileInfo::exists(kdeGlobals))
        return {};
    QSettings kde(kdeGlobals, QSettings::IniFormat);
    return kde.value(QStringLiteral("Icons/Theme")).toString().trimmed();
}

QStringList collectSystemIconThemeSeeds() {
    QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgHome.isEmpty())
        cfgHome = QDir::homePath() + QStringLiteral("/.config");

    const QString desktopEnv = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toUpper();
    QStringList ordered;
    auto push = [&](const QString& raw) {
        const QString clean = raw.trimmed();
        if (!clean.isEmpty() && clean != QLatin1String("hicolor") && !ordered.contains(clean))
            ordered.append(clean);
    };

    if (desktopEnv.contains(QLatin1String("KDE")) || desktopEnv.contains(QLatin1String("PLASMA"))) {
        push(readKdeIconTheme(cfgHome));
    } else if (desktopEnv.contains(QLatin1String("XFCE"))) {
        push(readXfconfIconTheme());
    } else if (desktopEnv.contains(QLatin1String("CINNAMON"))) {
        push(readGsettingsKey(QStringLiteral("org.cinnamon.desktop.interface"), QStringLiteral("icon-theme")));
    } else if (desktopEnv.contains(QLatin1String("MATE"))) {
        push(readGsettingsKey(QStringLiteral("org.mate.interface"), QStringLiteral("icon-theme")));
    } else if (desktopEnv.contains(QLatin1String("LXQT"))) {
        const QString lxqtConf = cfgHome + QStringLiteral("/lxqt/lxqt.conf");
        if (QFileInfo::exists(lxqtConf))
            push(QSettings(lxqtConf, QSettings::IniFormat).value(QStringLiteral("icon_theme")).toString());
    }

    push(readGsettingsKey(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("icon-theme")));
    push(readGtkIniIconTheme(cfgHome + QStringLiteral("/gtk-4.0/settings.ini")));
    push(readGtkIniIconTheme(cfgHome + QStringLiteral("/gtk-3.0/settings.ini")));
    push(readKdeIconTheme(cfgHome));
    push(readXfconfIconTheme());
    push(readGsettingsKey(QStringLiteral("org.cinnamon.desktop.interface"), QStringLiteral("icon-theme")));
    push(readGsettingsKey(QStringLiteral("org.mate.interface"), QStringLiteral("icon-theme")));

    const QString lxqtConf = cfgHome + QStringLiteral("/lxqt/lxqt.conf");
    if (QFileInfo::exists(lxqtConf))
        push(QSettings(lxqtConf, QSettings::IniFormat).value(QStringLiteral("icon_theme")).toString());

    const QString qt6ctConf = cfgHome + QStringLiteral("/qt6ct/qt6ct.conf");
    if (QFileInfo::exists(qt6ctConf))
        push(QSettings(qt6ctConf, QSettings::IniFormat).value(QStringLiteral("Appearance/icon_theme")).toString());

    const QString qt5ctConf = cfgHome + QStringLiteral("/qt5ct/qt5ct.conf");
    if (QFileInfo::exists(qt5ctConf))
        push(QSettings(qt5ctConf, QSettings::IniFormat).value(QStringLiteral("Appearance/icon_theme")).toString());

    push(QIcon::themeName());
    return ordered;
}

QMutex s_providerRegistryMutex;
QSet<IconProvider*> s_liveProviders;
std::atomic<int> s_themeGeneration { 1 };
std::atomic<bool> s_forceNestTheme { false };

bool isValidHexColor(const QString& s) {
    static const QRegularExpression re(QStringLiteral("^#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?$"));
    return re.match(s).hasMatch();
}

} // namespace

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_imageCache(64)
    , m_generation(s_themeGeneration.load()) {
    {
        QMutexLocker lock(&s_providerRegistryMutex);
        s_liveProviders.insert(this);
    }
    initThemes();
}

IconProvider::~IconProvider() {
    QMutexLocker lock(&s_providerRegistryMutex);
    s_liveProviders.remove(this);
}

QString IconProvider::detectSystemIconTheme() {
    const QStringList seeds = collectSystemIconThemeSeeds();
    return seeds.isEmpty() ? QStringLiteral("hicolor") : seeds.first();
}

bool IconProvider::isNestIconThemeActive() {
    if (s_forceNestTheme.load())
        return true;
    return detectSystemIconTheme().compare(QStringLiteral("Nest"), Qt::CaseInsensitive) == 0;
}

void IconProvider::setForceNestTheme(bool force) {
    if (s_forceNestTheme.exchange(force) != force)
        reloadAll();
}

bool IconProvider::forceNestTheme() {
    return s_forceNestTheme.load();
}

void IconProvider::reloadAll() {
    const int nextGen = s_themeGeneration.fetch_add(1) + 1;
    QList<IconProvider*> providers;
    {
        QMutexLocker lock(&s_providerRegistryMutex);
        providers = s_liveProviders.values();
    }
    for (IconProvider* p : providers) {
        QMutexLocker lock(&p->m_mutex);
        p->m_generation = nextGen;
        p->initThemes();
    }
}

void IconProvider::trimCaches() {
    QList<IconProvider*> providers;
    {
        QMutexLocker lock(&s_providerRegistryMutex);
        providers = s_liveProviders.values();
    }
    for (IconProvider* p : providers) {
        QMutexLocker lock(&p->m_mutex);
        p->m_imageCache.clear();
    }
}

void IconProvider::initThemes() {
    m_iconBaseDirs.clear();
    m_themeChain.clear();
    m_themes.clear();
    m_pathCache.clear();
    m_imageCache.clear();

    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");

    const QString appIconDir = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../share/icons"));
    const QString repoIconDir = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../data/icon-theme"));
    const QString repoIconDirUp = QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../../data/icon-theme"));
    QStringList candidates = {
        QDir::homePath() + QStringLiteral("/.icons"),
        dataHome + QStringLiteral("/icons"),
        appIconDir,
        repoIconDir,
        repoIconDirUp,
        QStringLiteral("/usr/local/share/icons"),
        QStringLiteral("/usr/share/icons"),
    };
    const QString xdgDataDirs = qEnvironmentVariable("XDG_DATA_DIRS");
    if (!xdgDataDirs.isEmpty()) {
        for (const QString& base : xdgDataDirs.split(QLatin1Char(':'), Qt::SkipEmptyParts))
            candidates.append(QDir::cleanPath(base) + QStringLiteral("/icons"));
    }
    for (const QString& d : candidates) {
        if (QFileInfo::exists(d) && !m_iconBaseDirs.contains(d))
            m_iconBaseDirs.append(d);
    }

    QStringList seeds = collectSystemIconThemeSeeds();
    if (s_forceNestTheme.load()) {
        seeds.removeAll(QStringLiteral("Nest"));
        seeds.prepend(QStringLiteral("Nest"));
    }
    m_nestThemeActive = s_forceNestTheme.load() ||
        (!seeds.isEmpty() && seeds.first().compare(QStringLiteral("Nest"), Qt::CaseInsensitive) == 0);

    auto pushSeed = [&](const QString& name) {
        const QString clean = name.trimmed();
        if (!clean.isEmpty() && clean != QLatin1String("hicolor") && !seeds.contains(clean))
            seeds.append(clean);
    };

    const QStringList fallbacks = {
        QStringLiteral("Papirus-Dark"),
        QStringLiteral("Papirus"),
        QStringLiteral("breeze-dark"),
        QStringLiteral("breeze"),
        QStringLiteral("Adwaita"),
        QStringLiteral("AdwaitaLegacy"),
        QStringLiteral("hicolor"),
    };
    for (const QString& fb : fallbacks)
        pushSeed(fb);
    if (!seeds.contains(QStringLiteral("hicolor")))
        seeds.append(QStringLiteral("hicolor"));

    for (const QString& seed : seeds)
        loadTheme(seed, m_themeChain);

    if (!m_themes.contains(QStringLiteral("Nest"))) {
        QStringList previewChain;
        loadTheme(QStringLiteral("Nest"), previewChain);
    }
}

void IconProvider::loadTheme(const QString& themeName, QStringList& orderedNames) {
    if (themeName.isEmpty() || orderedNames.contains(themeName))
        return;

    QString themeDir;
    QString indexFile;
    for (const QString& base : std::as_const(m_iconBaseDirs)) {
        const QString cand = base + QLatin1Char('/') + themeName;
        const QString idx = cand + QStringLiteral("/index.theme");
        if (QFileInfo::exists(idx)) {
            themeDir = cand;
            indexFile = idx;
            break;
        }
    }
    if (themeDir.isEmpty())
        return;

    orderedNames.append(themeName);

    IconThemeData data;
    data.baseDir = themeDir;

    // Parse index.theme [Icon Theme] Directories, Inherits, and per-dir Size/Type/Context cleanly
    QFile f(indexFile);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QString currentGroup;
        QStringList rawDirs;
        QHash<QString, int> dirSizes;
        QHash<QString, bool> dirScalable;
        QHash<QString, bool> dirSymbolicOnly;

        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
                currentGroup = line.mid(1, line.size() - 2).trimmed();
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0)
                continue;
            const QString k = line.left(eq).trimmed();
            const QString v = line.mid(eq + 1).trimmed();

            if (currentGroup == QLatin1String("Icon Theme")) {
                if (k == QLatin1String("Inherits")) {
                    for (const QString& inh : v.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                        const QString clean = inh.trimmed();
                        if (!clean.isEmpty())
                            data.inherits.append(clean);
                    }
                } else if (k == QLatin1String("Directories")) {
                    for (const QString& d : v.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                        const QString clean = d.trimmed();
                        if (!clean.isEmpty())
                            rawDirs.append(clean);
                    }
                }
            } else if (!currentGroup.isEmpty()) {
                if (k == QLatin1String("Size"))
                    dirSizes.insert(currentGroup, v.toInt());
                else if (k == QLatin1String("Type") && v.compare(QLatin1String("Scalable"), Qt::CaseInsensitive) == 0)
                    dirScalable.insert(currentGroup, true);
                else if (k == QLatin1String("Context") &&
                         (v.compare(QLatin1String("Emblems"), Qt::CaseInsensitive) == 0 ||
                          v.compare(QLatin1String("Animations"), Qt::CaseInsensitive) == 0))
                    dirSymbolicOnly.insert(currentGroup, true);
            }
        }

        for (const QString& d : rawDirs) {
            if (dirSymbolicOnly.value(d, false))
                continue;
            // Skip symbolic monochrome subdirs when full-color mime/place icons exist
            if (d.contains(QLatin1String("/symbolic")) || d.endsWith(QLatin1String("-symbolic")))
                continue;
            ThemeDir td;
            td.relPath = d;
            td.scalable = dirScalable.value(d, d.contains(QLatin1String("scalable")));
            td.size = dirSizes.value(d, 48);
            if (td.size <= 0)
                td.size = 48;
            if (QFileInfo::exists(themeDir + QLatin1Char('/') + d))
                data.dirs.append(td);
        }
    }

    m_themes.insert(themeName, std::move(data));

    const QStringList inheritsCopy = m_themes.value(themeName).inherits;
    for (const QString& inh : inheritsCopy)
        loadTheme(inh, orderedNames);
}

QString IconProvider::findInThemeChain(const QString& name, int targetSize, bool preferNest) {
    if (name.isEmpty())
        return {};

    const QStringList chain = (preferNest && m_themes.contains(QStringLiteral("Nest")))
        ? QStringList{ QStringLiteral("Nest") }
        : m_themeChain;

    // Order preference score: match closest >= targetSize, prefer 48/64/scalable, then smaller
    for (const QString& themeName : std::as_const(chain)) {
        const auto it = m_themes.constFind(themeName);
        if (it == m_themes.constEnd())
            continue;

        QList<const ThemeDir*> sortedDirs;
        sortedDirs.reserve(it->dirs.size());
        for (const ThemeDir& td : it->dirs)
            sortedDirs.append(&td);

        std::stable_sort(sortedDirs.begin(), sortedDirs.end(), [targetSize](const ThemeDir* a, const ThemeDir* b) {
            auto score = [targetSize](const ThemeDir* d) -> int {
                if (d->size == targetSize)
                    return 0;
                if (d->scalable)
                    return 1;
                if (d->size >= targetSize)
                    return 10 + (d->size - targetSize);
                return 200 + (targetSize - d->size);
            };
            const int sa = score(a);
            const int sb = score(b);
            if (sa != sb)
                return sa < sb;
            // Prefer places / mimetypes / devices / apps before actions/panel
            auto catRank = [](const QString& p) -> int {
                if (p.contains(QLatin1String("places"))) return 0;
                if (p.contains(QLatin1String("mimetypes"))) return 1;
                if (p.contains(QLatin1String("apps"))) return 2;
                if (p.contains(QLatin1String("devices"))) return 3;
                return 4;
            };
            return catRank(a->relPath) < catRank(b->relPath);
        });

        for (const ThemeDir* td : sortedDirs) {
            const QString base = it->baseDir + QLatin1Char('/') + td->relPath + QLatin1Char('/') + name;
            if (QFileInfo::exists(base + QStringLiteral(".svg")))
                return base + QStringLiteral(".svg");
            if (QFileInfo::exists(base + QStringLiteral(".png")))
                return base + QStringLiteral(".png");
        }
    }
    return {};
}

QString IconProvider::resolveIconPath(const QString& iconName, int targetSize, bool preferNest) {
    const QString cacheKey = preferNest
        ? QStringLiteral("N:%1:%2").arg(iconName).arg(targetSize)
        : QStringLiteral("%1:%2").arg(iconName).arg(targetSize);
    if (const auto it = m_pathCache.constFind(cacheKey); it != m_pathCache.constEnd())
        return it.value();

    if (iconName == QLatin1String("dev.nest.FileManager")) {
        const QString builtinSvg = QStringLiteral(":/icons/dev.nest.FileManager.svg");
        if (QFileInfo::exists(builtinSvg)) {
            m_pathCache.insert(cacheKey, builtinSvg);
            return builtinSvg;
        }
    }

    QStringList candidates;
    candidates.append(iconName);

    if (iconName == QLatin1String("inode-directory")) {
        candidates << QStringLiteral("folder") << QStringLiteral("gtk-directory");
    } else if (iconName == QLatin1String("folder-downloads")) {
        candidates << QStringLiteral("folder-download");
    } else if (iconName == QLatin1String("folder-download")) {
        candidates << QStringLiteral("folder-downloads");
    } else if (iconName == QLatin1String("user-home")) {
        candidates << QStringLiteral("folder-home") << QStringLiteral("folder");
    } else if (iconName.startsWith(QLatin1String("folder-"))) {
        candidates << QStringLiteral("folder") << QStringLiteral("inode-directory");
    } else {
        // Handle hierarchical MIME icon names e.g. text-x-c++src, application-vnd.foo, application-x-shellscript
        const QString slashDash = QString(iconName).replace(QLatin1Char('/'), QLatin1Char('-'));
        if (slashDash != iconName)
            candidates << slashDash;

        if (iconName.startsWith(QLatin1String("text/")) || iconName.startsWith(QLatin1String("text-")))
            candidates << QStringLiteral("text-x-generic") << QStringLiteral("text-plain");
        else if (iconName.startsWith(QLatin1String("image-")))
            candidates << QStringLiteral("image-x-generic");
        else if (iconName.startsWith(QLatin1String("video-")))
            candidates << QStringLiteral("video-x-generic");
        else if (iconName.startsWith(QLatin1String("audio-")))
            candidates << QStringLiteral("audio-x-generic");
        else if (iconName.contains(QLatin1String("zip")) || iconName.contains(QLatin1String("archive")) ||
                 iconName.contains(QLatin1String("tar")) || iconName.contains(QLatin1String("compressed")))
            candidates << QStringLiteral("package-x-generic") << QStringLiteral("application-x-archive");
        else if (iconName.startsWith(QLatin1String("font-")))
            candidates << QStringLiteral("font-x-generic");

        candidates << QStringLiteral("application-x-generic") << QStringLiteral("text-x-generic")
                   << QStringLiteral("unknown");
    }

    QString resolved;
    for (const QString& cand : std::as_const(candidates)) {
        resolved = findInThemeChain(cand, targetSize, preferNest);
        if (!resolved.isEmpty())
            break;
    }

    m_pathCache.insert(cacheKey, resolved);
    return resolved;
}

QImage IconProvider::renderFallbackGlyph(const QString& iconName, int w, int h) {
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);

    const bool isFolder = (iconName == QLatin1String("inode-directory") || iconName.startsWith(QLatin1String("folder")) ||
                           iconName == QLatin1String("user-home"));
    if (isFolder) {
        p.setBrush(QColor(QStringLiteral("#e59a54")));
        p.drawRoundedRect(QRectF(w * 0.10, h * 0.18, w * 0.36, h * 0.18), w * 0.06, h * 0.06);
        p.setBrush(QColor(QStringLiteral("#f2b475")));
        p.drawRoundedRect(QRectF(w * 0.10, h * 0.25, w * 0.80, h * 0.58), w * 0.09, h * 0.09);
    } else {
        p.setBrush(QColor(QStringLiteral("#c9bcb2")));
        p.drawRoundedRect(QRectF(w * 0.18, h * 0.10, w * 0.64, h * 0.80), w * 0.09, h * 0.09);
        p.setBrush(QColor(QStringLiteral("#928479")));
        p.drawRoundedRect(QRectF(w * 0.28, h * 0.34, w * 0.44, h * 0.07), 3, 3);
        p.drawRoundedRect(QRectF(w * 0.28, h * 0.48, w * 0.34, h * 0.07), 3, 3);
        p.drawRoundedRect(QRectF(w * 0.28, h * 0.62, w * 0.38, h * 0.07), 3, 3);
    }
    return img;
}

namespace {

IconProvider& sharedIconProvider() {
    static IconProvider s_shared;
    return s_shared;
}

} // namespace

QImage IconProvider::renderIconImage(const QString& iconName, int size) {
    const int px = std::clamp(size, 16, 256);
    return sharedIconProvider().loadIconUnencoded(iconName, px, px);
}

QString IconProvider::canonicalIconKey(const QString& iconName, int size) {
    auto& provider = sharedIconProvider();
    const int px = std::clamp(size, 16, 256);
    const QString decoded = iconName.trimmed();
    QString filePath;
    {
        QMutexLocker lock(&provider.m_mutex);
        filePath = provider.resolveIconPath(decoded, px, false);
    }
    if (filePath.isEmpty())
        return decoded;
    const QString canonical = QFileInfo(filePath).canonicalFilePath();
    return canonical.isEmpty() ? filePath : canonical;
}

QImage IconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const int w = requestedSize.width() > 0 ? std::clamp(requestedSize.width(), 16, 256) : 64;
    const int h = requestedSize.height() > 0 ? std::clamp(requestedSize.height(), 16, 256) : 64;

    const int qIdx = id.indexOf(QLatin1Char('?'));
    const QString rawPath = qIdx >= 0 ? id.left(qIdx) : id;
    const QString decoded = QUrl::fromPercentEncoding(rawPath.toUtf8()).trimmed();

    QString accentColor;
    bool preferNest = false;
    if (qIdx >= 0) {
        const QUrlQuery query(id.mid(qIdx + 1));
        const QString a = QUrl::fromPercentEncoding(query.queryItemValue(QStringLiteral("a"), QUrl::FullyEncoded).toUtf8()).trimmed();
        const QString f = QUrl::fromPercentEncoding(query.queryItemValue(QStringLiteral("f"), QUrl::FullyEncoded).toUtf8()).trimmed();
        const QString p = QUrl::fromPercentEncoding(query.queryItemValue(QStringLiteral("p"), QUrl::FullyEncoded).toUtf8()).trimmed();
        if (isValidHexColor(a))
            accentColor = a;
        else if (isValidHexColor(f))
            accentColor = f;
        else if (isValidHexColor(p))
            accentColor = p;
        preferNest = query.queryItemValue(QStringLiteral("nest")) == QLatin1String("1");
    }

    QImage img = loadIconUnencoded(decoded, w, h, accentColor, preferNest);
    if (size)
        *size = img.size();
    return img;
}

QImage IconProvider::loadIconUnencoded(const QString& iconName, int w, int h,
                                       const QString& accentColor, bool preferNest) {
    const int target = std::max(w, h);
    const QString decoded = iconName.trimmed();

    QString filePath;
    bool nestActive = false;
    int gen = 0;
    {
        QMutexLocker lock(&m_mutex);
        filePath = resolveIconPath(decoded, target, preferNest);
        nestActive = m_nestThemeActive;
        gen = m_generation;
    }

    // Only Nest folder SVGs (scalable/places/) recolor dynamically inside Nest.
    // Archives (scalable/mimetypes/) and files always keep their own MD3 colors.
    const bool recolorFolder = (nestActive || preferNest) && !accentColor.isEmpty()
        && filePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)
        && filePath.contains(QLatin1String("/Nest/scalable/places/"));

    const QString cacheKey = recolorFolder
        ? QStringLiteral("%1@%2x%3#%4:%5:%6").arg(decoded).arg(w).arg(h).arg(gen).arg(accentColor, preferNest ? QStringLiteral("N") : QStringLiteral("S"))
        : (preferNest ? QStringLiteral("N:%1@%2x%3#%4").arg(decoded).arg(w).arg(h).arg(gen)
                      : QStringLiteral("%1@%2x%3#%4").arg(decoded).arg(w).arg(h).arg(gen));

    {
        QMutexLocker lock(&m_mutex);
        if (const QImage* cached = m_imageCache.object(cacheKey))
            return *cached;
    }

    QImage img;
    if (!filePath.isEmpty()) {
        if (filePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)) {
            std::unique_ptr<QSvgRenderer> renderer;
            if (recolorFolder) {
                QFile svgFile(filePath);
                if (svgFile.open(QIODevice::ReadOnly)) {
                    const auto [frontCol, backCol, glyphCol] = nest::theme::deriveFolderColors(QColor(accentColor));
                    const QByteArray backHex = backCol.name(QColor::HexRgb).toUtf8();
                    const QByteArray frontHex = frontCol.name(QColor::HexRgb).toUtf8();
                    const QByteArray glyphHex = glyphCol.name(QColor::HexRgb).toUtf8();
                    QByteArray svgBytes = svgFile.readAll();
                    svgBytes.replace("#6690DE", backHex);
                    svgBytes.replace("#6690de", backHex);
                    svgBytes.replace("#ACC7FF", frontHex);
                    svgBytes.replace("#acc7ff", frontHex);
                    svgBytes.replace("#002F67", glyphHex);
                    svgBytes.replace("#002f67", glyphHex);
                    svgBytes.replace("#0054A4", backHex);
                    svgBytes.replace("#0054a4", backHex);
                    svgBytes.replace("#96BDFF", frontHex);
                    svgBytes.replace("#96bdff", frontHex);
                    renderer = std::make_unique<QSvgRenderer>(svgBytes);
                }
            } else {
                renderer = std::make_unique<QSvgRenderer>(filePath);
            }
            if (renderer && renderer->isValid()) {
                QSize box = renderer->defaultSize();
                if (box.isEmpty())
                    box = QSize(w, h);
                else
                    box.scale(w, h, Qt::KeepAspectRatio);
                img = QImage(w, h, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                QPainter painter(&img);
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                const QRectF targetRect((w - box.width()) / 2.0, (h - box.height()) / 2.0, box.width(), box.height());
                renderer->render(&painter, targetRect);
            }
        } else {
            QImage loaded(filePath);
            if (!loaded.isNull()) {
                img = loaded.scaled(w, h, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_ARGB32_Premultiplied);
            }
        }
    }

    if (img.isNull())
        img = renderFallbackGlyph(decoded, w, h);

    {
        QMutexLocker lock(&m_mutex);
        m_imageCache.insert(cacheKey, new QImage(img));
    }
    return img;
}

namespace {

const std::shared_ptr<ThumbnailProvider::CacheStore>& sharedThumbStore() {
    static const std::shared_ptr<ThumbnailProvider::CacheStore> s_store = []() {
        auto s = std::make_shared<ThumbnailProvider::CacheStore>();
        s->memCache.setMaxCost(16 * 1024 * 1024);
        s->missCache.setMaxCost(512);
        return s;
    }();
    return s_store;
}

class ThumbResponse : public QQuickImageResponse {
public:
    ThumbResponse(QImage readyImage, QString error)
        : m_image(std::move(readyImage))
        , m_error(std::move(error)) {
        QMetaObject::invokeMethod(this, [this]() {
            emit finished();
        }, Qt::QueuedConnection);
    }

    explicit ThumbResponse(QString path, QString cacheKey, QSize requestedSize, QThreadPool* pool,
        std::shared_ptr<ThumbnailProvider::CacheStore> store)
        : m_path(std::move(path))
        , m_cacheKey(std::move(cacheKey))
        , m_requestedSize(requestedSize)
        , m_cancelled(std::make_shared<std::atomic_bool>(false))
        , m_pool(pool)
        , m_store(std::move(store)) {
        pool->start([this, cancelled = m_cancelled, path = m_path, cacheKey = m_cacheKey,
                     req = m_requestedSize, store = m_store]() {
            if (cancelled->load()) {
                finish(QImage(), QStringLiteral("Cancelled"));
                return;
            }
            QImage img = loadOrGenerate(path, req, *cancelled);
            if (cancelled->load()) {
                finish(QImage(), QStringLiteral("Cancelled"));
                return;
            }
            if (img.isNull()) {
                if (store) {
                    QMutexLocker lock(&store->mutex);
                    store->missCache.insert(cacheKey, new bool(true));
                }
                finish(QImage(), QStringLiteral("Unavailable"));
            } else {
                if (store) {
                    const qsizetype bytes = std::max<qsizetype>(1, img.sizeInBytes());
                    QMutexLocker lock(&store->mutex);
                    store->missCache.remove(cacheKey);
                    if (bytes <= store->memCache.maxCost())
                        store->memCache.insert(cacheKey, new QImage(img), bytes);
                }
                finish(std::move(img), QString());
            }
        });
    }

    QQuickTextureFactory* textureFactory() const override {
        return m_image.isNull() ? nullptr : QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    QString errorString() const override { return m_error; }

    void cancel() override {
        if (m_cancelled)
            m_cancelled->store(true);
    }

private:
    void finish(QImage img, QString err) {
        m_image = std::move(img);
        m_error = std::move(err);
        emit finished();
    }

    static QString thumbCacheDir() {
        QString cacheHome = qEnvironmentVariable("XDG_CACHE_HOME");
        if (cacheHome.isEmpty())
            cacheHome = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
        if (cacheHome.isEmpty())
            cacheHome = QDir::homePath() + QStringLiteral("/.cache");
        return cacheHome + QStringLiteral("/thumbnails/normal");
    }

    static QImage scaleKeepingAspect(const QImage& src, int targetPx) {
        if (src.isNull())
            return {};
        if (src.width() <= targetPx && src.height() <= targetPx)
            return src;
        return src.scaled(targetPx, targetPx, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    static QImage loadOrGenerate(const QString& path, const QSize& req, const std::atomic_bool& cancelled) {
        const QFileInfo fi(path);
        if (!fi.exists() || fi.isDir() || fi.size() <= 0)
            return {};

        const int targetPx = std::clamp(std::max(req.width(), req.height()), 96, 256);
        const QByteArray fileUri = QUrl::fromLocalFile(fi.absoluteFilePath()).toEncoded(QUrl::FullyEncoded);
        const QByteArray md5 = QCryptographicHash::hash(fileUri, QCryptographicHash::Md5).toHex();
        const QString cacheDir = thumbCacheDir();
        const QString cacheFile = cacheDir + QLatin1Char('/') + QString::fromLatin1(md5) + QStringLiteral(".png");
        const qint64 mtimeSec = fi.lastModified().toSecsSinceEpoch();

        if (QFileInfo::exists(cacheFile)) {
            QImageReader cachedReader(cacheFile, "png");
            const QString cachedMtime = cachedReader.text(QStringLiteral("Thumb::MTime"));
            if (!cachedMtime.isEmpty() && cachedMtime.toLongLong() == mtimeSec) {
                QImage cached = cachedReader.read();
                if (!cached.isNull())
                    return scaleKeepingAspect(cached, targetPx);
            }
        }

        if (cancelled.load())
            return {};

        QMimeDatabase mimeDb;
        const QString mime = mimeDb.mimeTypeForFile(fi, QMimeDatabase::MatchDefault).name();
        const QString suffix = fi.suffix().toLower();
        QImage result;

        if (mime == QLatin1String("image/svg+xml") || suffix == QLatin1String("svg") ||
            suffix == QLatin1String("svgz")) {
            QSvgRenderer renderer(fi.filePath());
            if (renderer.isValid()) {
                QSize def = renderer.defaultSize();
                if (def.isEmpty())
                    def = QSize(256, 256);
                def.scale(256, 256, Qt::KeepAspectRatio);
                QImage img(def, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                QPainter painter(&img);
                renderer.render(&painter);
                result = img;
            }
        } else if (mime.startsWith(QLatin1String("image/"))) {
            QImageReader reader(fi.filePath());
            reader.setAutoTransform(true);
            QSize orig = reader.size();
            if (orig.isValid() && (orig.width() > 256 || orig.height() > 256)) {
                orig.scale(256, 256, Qt::KeepAspectRatio);
                reader.setScaledSize(orig);
            }
            result = reader.read();
        } else if (mime.startsWith(QLatin1String("video/"))) {
            const QString tool = QStandardPaths::findExecutable(QStringLiteral("ffmpegthumbnailer"));
            if (!tool.isEmpty()) {
                QTemporaryFile tmp(QDir::tempPath() + QStringLiteral("/nest_thumb_XXXXXX.png"));
                if (tmp.open()) {
                    const QString tmpName = tmp.fileName();
                    tmp.close();
                    QProcess proc;
                    proc.start(tool, { QStringLiteral("-i"), fi.filePath(), QStringLiteral("-o"), tmpName,
                                         QStringLiteral("-s"), QStringLiteral("256") });
                    if (proc.waitForFinished(4000) && proc.exitStatus() == QProcess::NormalExit &&
                        proc.exitCode() == 0) {
                        result.load(tmpName, "PNG");
                    }
                }
            }
            if (result.isNull()) {
                const QString ff = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
                if (!ff.isEmpty()) {
                    QProcess proc;
                    proc.start(ff, { QStringLiteral("-v"), QStringLiteral("quiet"),
                                       QStringLiteral("-ss"), QStringLiteral("00:00:01"),
                                       QStringLiteral("-i"), fi.filePath(),
                                       QStringLiteral("-frames:v"), QStringLiteral("1"),
                                       QStringLiteral("-vf"), QStringLiteral("scale=256:-1"),
                                       QStringLiteral("-f"), QStringLiteral("image2pipe"),
                                       QStringLiteral("-vcodec"), QStringLiteral("png"), QStringLiteral("-") });
                    if (proc.waitForFinished(3500) && proc.exitStatus() == QProcess::NormalExit &&
                        proc.exitCode() == 0) {
                        result.loadFromData(proc.readAllStandardOutput(), "PNG");
                    }
                }
            }
        } else if (mime.startsWith(QLatin1String("audio/")) ||
                   QSet<QString>{ QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"),
                       QStringLiteral("oga"), QStringLiteral("opus"), QStringLiteral("wav"),
                       QStringLiteral("m4a"), QStringLiteral("aac"), QStringLiteral("alac"),
                       QStringLiteral("wma"), QStringLiteral("aiff") }
                       .contains(suffix)) {
            result = extractAudioCoverArt(fi.filePath(), suffix);
        } else if (mime == QLatin1String("application/pdf")) {
            const QString tool = QStandardPaths::findExecutable(QStringLiteral("pdftoppm"));
            if (!tool.isEmpty()) {
                QTemporaryFile tmp(QDir::tempPath() + QStringLiteral("/nest_pdf_XXXXXX"));
                if (tmp.open()) {
                    const QString prefix = tmp.fileName();
                    tmp.close();
                    QFile::remove(prefix);
                    QProcess proc;
                    proc.start(tool, { QStringLiteral("-png"), QStringLiteral("-singlefile"),
                                         QStringLiteral("-f"), QStringLiteral("1"), QStringLiteral("-l"),
                                         QStringLiteral("1"), QStringLiteral("-scale-to"), QStringLiteral("256"),
                                         fi.filePath(), prefix });
                    const QString outPng = prefix + QStringLiteral(".png");
                    if (proc.waitForFinished(4000) && proc.exitStatus() == QProcess::NormalExit &&
                        proc.exitCode() == 0 && QFileInfo::exists(outPng)) {
                        result.load(outPng, "PNG");
                    }
                    QFile::remove(outPng);
                }
            }
        }

        if (result.isNull() && !cancelled.load())
            result = PluginManager::instance()->generateThumbnail(fi.filePath(), mime, 256);

        if (result.isNull() || cancelled.load())
            return {};

        const QImage toCache = scaleKeepingAspect(result, 256);
        QDir().mkpath(cacheDir);
        QTemporaryFile cacheTmp(cacheDir + QStringLiteral("/.tmp_XXXXXX.png"));
        if (cacheTmp.open()) {
            QImage tagged = toCache;
            tagged.setText(QStringLiteral("Thumb::URI"), QString::fromLatin1(fileUri));
            tagged.setText(QStringLiteral("Thumb::MTime"), QString::number(mtimeSec));
            if (tagged.save(&cacheTmp, "PNG")) {
                const QString tmpPath = cacheTmp.fileName();
                cacheTmp.setAutoRemove(false);
                cacheTmp.close();
                QFile::remove(cacheFile);
                if (!QFile::rename(tmpPath, cacheFile))
                    QFile::remove(tmpPath);
            }
        }

        return scaleKeepingAspect(toCache, targetPx);
    }

    QString m_path;
    QString m_cacheKey;
    QSize m_requestedSize;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QThreadPool* m_pool = nullptr;
    std::shared_ptr<ThumbnailProvider::CacheStore> m_store;
    QImage m_image;
    QString m_error;
};

} // namespace

ThumbnailProvider::ThumbnailProvider()
    : m_store(sharedThumbStore()) {
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount(), 4, 8));
}

ThumbnailProvider::~ThumbnailProvider() {
    m_pool.waitForDone(1500);
}

void ThumbnailProvider::trimCaches() {
    const auto& store = sharedThumbStore();
    QMutexLocker lock(&store->mutex);
    store->memCache.clear();
    store->missCache.clear();
}

void ThumbnailProvider::setMaxCacheBytes(qsizetype bytes) {
    const auto& store = sharedThumbStore();
    QMutexLocker lock(&store->mutex);
    store->memCache.setMaxCost(std::max<qsizetype>(1024 * 1024, bytes));
}

QQuickImageResponse* ThumbnailProvider::requestImageResponse(const QString& id, const QSize& requestedSize) {
    const int qIdx = id.indexOf(QLatin1Char('?'));
    const QString rawPath = qIdx >= 0 ? id.left(qIdx) : id;
    const QString decodedPath = QUrl::fromPercentEncoding(rawPath.toUtf8());
    const int targetPx = std::clamp(std::max(requestedSize.width(), requestedSize.height()), 96, 256);
    const QString cacheKey = id + QLatin1Char('@') + QString::number(targetPx);

    if (m_store) {
        QMutexLocker lock(&m_store->mutex);
        if (const QImage* cached = m_store->memCache.object(cacheKey))
            return new ThumbResponse(*cached, QString());
        if (m_store->missCache.contains(cacheKey))
            return new ThumbResponse(QImage(), QStringLiteral("Unavailable"));
    }

    return new ThumbResponse(decodedPath, cacheKey, requestedSize, &m_pool, m_store);
}

} // namespace nest::core
