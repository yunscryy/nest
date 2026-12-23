#include "thumbnailprovider.hpp"

#include <qcryptographichash.h>
#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qicon.h>
#include <qimagereader.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qmetaobject.h>
#include <qmimedatabase.h>
#include <qpainter.h>
#include <qpainterpath.h>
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

#ifdef NEST_HAS_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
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

    const QString qtengineConf = cfgHome + QStringLiteral("/qtengine/config.json");
    if (QFileInfo::exists(qtengineConf)) {
        QFile f(qtengineConf);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject())
                push(doc.object().value(QStringLiteral("theme")).toObject().value(QStringLiteral("iconTheme")).toString());
        }
    }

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
    , m_imageCache(96)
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
    bool isLight = false;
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
        isLight = query.queryItemValue(QStringLiteral("l")) == QLatin1String("1");
    }

    QImage img = loadIconUnencoded(decoded, w, h, accentColor, preferNest, isLight);
    if (size)
        *size = img.size();
    return img;
}

QImage IconProvider::loadIconUnencoded(const QString& iconName, int w, int h,
                                       const QString& accentColor, bool preferNest, bool isLight) {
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

    // Only Nest folder SVGs (scalable/places/) recolor dynamically to the user's accent color.
    // Nest file icons (scalable/mimetypes/) keep their own hues, with richer tones on light themes.
    const bool isNestPlaceSvg = (nestActive || preferNest)
        && filePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)
        && filePath.contains(QLatin1String("/Nest/scalable/places/"));
    const bool isNestMimeSvg = (nestActive || preferNest)
        && filePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive)
        && filePath.contains(QLatin1String("/Nest/scalable/mimetypes/"));
    const bool recolorFolder = isNestPlaceSvg && !accentColor.isEmpty();
    const bool recolorLightMime = isNestMimeSvg && isLight;

    const QString cacheKey = recolorFolder
        ? QStringLiteral("%1@%2x%3#%4:%5:%6:%7").arg(decoded).arg(w).arg(h).arg(gen).arg(accentColor, preferNest ? QStringLiteral("N") : QStringLiteral("S"), isLight ? QStringLiteral("L") : QStringLiteral("D"))
        : (recolorLightMime
            ? QStringLiteral("%1@%2x%3#%4:%5:L").arg(decoded).arg(w).arg(h).arg(gen).arg(preferNest ? QStringLiteral("N") : QStringLiteral("S"))
            : (preferNest ? QStringLiteral("N:%1@%2x%3#%4").arg(decoded).arg(w).arg(h).arg(gen)
                          : QStringLiteral("%1@%2x%3#%4").arg(decoded).arg(w).arg(h).arg(gen)));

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
                    const auto [frontCol, backCol, glyphCol] = nest::theme::deriveFolderColors(QColor(accentColor), isLight);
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
            } else if (recolorLightMime) {
                QFile svgFile(filePath);
                if (svgFile.open(QIODevice::ReadOnly)) {
                    QByteArray svgBytes = svgFile.readAll();
                    static const struct { const char* from; const char* to; } kLightMimeMap[] = {
                        // red
                        { "#FFB4AB", "#FF9B90" }, { "#DB7267", "#C25E54" },
                        // orange
                        { "#FFB783", "#FF9F54" }, { "#D27B33", "#B96720" },
                        // green
                        { "#96D783", "#86C674" }, { "#629F53", "#4E8A40" },
                        // teal
                        { "#6DD8CC", "#5BC7BC" }, { "#2BA196", "#008B81" },
                        // cyan
                        { "#6BD6DF", "#58C5CF" }, { "#269FA8", "#008A92" },
                        // sky
                        { "#7DD1FB", "#6CC0E9" }, { "#419AC2", "#2485AC" },
                        // blue
                        { "#ACC7FF", "#91B6FF" }, { "#6690DE", "#507BC8" },
                        // indigo
                        { "#C3C0FF", "#B0AEFF" }, { "#8987DF", "#7573C9" },
                        // purple
                        { "#DCB8FF", "#CEA5F5" }, { "#A780CD", "#916CB7" },
                        // pink
                        { "#FFAFD6", "#FA97CA" }, { "#CF72A4", "#B75E8F" },
                        // gray
                        { "#C6C6C7", "#D6D7D9" }, { "#909192", "#A4A6A9" },
                    };
                    for (const auto& m : kLightMimeMap) {
                        svgBytes.replace(m.from, m.to);
                        const QByteArray low = QByteArray(m.from).toLower();
                        svgBytes.replace(low, m.to);
                    }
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
        s->memCache.setMaxCost(8 * 1024 * 1024);
        s->missCache.setMaxCost(512);
        return s;
    }();
    return s_store;
}

static inline quint16 readLe16(const uchar* p) {
    return static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8);
}
static inline quint32 readLe32(const uchar* p) {
    return static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8)
         | (static_cast<quint32>(p[2]) << 16) | (static_cast<quint32>(p[3]) << 24);
}
static inline void writeLe16(QByteArray& out, quint16 v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
}
static inline void writeLe32(QByteArray& out, quint32 v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 24) & 0xFFu));
}

static QImage extractPeExeIcon(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const qint64 fsz = f.size();
    if (fsz < 0x100 || fsz > 128LL * 1024 * 1024)
        return {};
    const uchar* mapped = f.map(0, fsz);
    QByteArray fallbackBuf;
    const uchar* data = mapped;
    const quint64 len = static_cast<quint64>(fsz);
    if (!data) {
        if (fsz > 32LL * 1024 * 1024)
            return {};
        fallbackBuf = f.readAll();
        if (static_cast<quint64>(fallbackBuf.size()) != len)
            return {};
        data = reinterpret_cast<const uchar*>(fallbackBuf.constData());
    }

    auto has = [len](quint64 off, quint64 n) -> bool {
        return off <= len && n <= (len - off);
    };
    if (!has(0, 0x40) || data[0] != 'M' || data[1] != 'Z')
        return {};
    const quint32 peOff = readLe32(data + 0x3C);
    if (!has(peOff, 24) || std::memcmp(data + peOff, "PE\0\0", 4) != 0)
        return {};

    const quint16 numSections = readLe16(data + peOff + 6);
    const quint16 optSize = readLe16(data + peOff + 20);
    const quint64 optOff = static_cast<quint64>(peOff) + 24;
    if (!has(optOff, optSize) || optSize < 0x60)
        return {};
    const quint16 magic = readLe16(data + optOff);
    quint64 ddOff = 0;
    quint32 numDd = 0;
    if (magic == 0x010B && optSize >= 0x78) {
        numDd = readLe32(data + optOff + 0x5C);
        ddOff = optOff + 0x60;
    } else if (magic == 0x020B && optSize >= 0x88) {
        numDd = readLe32(data + optOff + 0x6C);
        ddOff = optOff + 0x70;
    } else {
        return {};
    }
    if (numDd <= 2 || !has(ddOff + 16, 8))
        return {};
    const quint32 rsrcRva = readLe32(data + ddOff + 16);
    const quint32 rsrcSize = readLe32(data + ddOff + 20);
    if (rsrcRva == 0 || rsrcSize < 16)
        return {};

    struct Sec { quint32 va, vsize, rawPtr, rawSize; };
    const quint64 secTableOff = optOff + optSize;
    if (!has(secTableOff, static_cast<quint64>(numSections) * 40))
        return {};
    QVector<Sec> sections;
    const int secCount = std::min<int>(numSections, 96);
    sections.reserve(secCount);
    for (int i = 0; i < secCount; ++i) {
        const uchar* s = data + secTableOff + i * 40;
        sections.push_back({ readLe32(s + 12), readLe32(s + 8), readLe32(s + 20), readLe32(s + 16) });
    }
    auto rvaToOff = [&](quint32 rva, quint64 need) -> quint64 {
        for (const Sec& s : sections) {
            const quint32 span = std::max(s.vsize, s.rawSize);
            if (rva >= s.va && rva < s.va + span) {
                const quint32 delta = rva - s.va;
                if (delta < s.rawSize && has(static_cast<quint64>(s.rawPtr) + delta, need))
                    return static_cast<quint64>(s.rawPtr) + delta;
            }
        }
        return 0;
    };

    const quint64 rsrcBase = rvaToOff(rsrcRva, 16);
    if (rsrcBase == 0)
        return {};

    struct IconDataEntry { quint32 id; quint32 rva; quint32 size; };
    QHash<quint32, IconDataEntry> icons;
    QVector<IconDataEntry> groups;

    auto readDataEntry = [&](quint32 relOff) -> IconDataEntry {
        const quint64 o = rsrcBase + relOff;
        if (!has(o, 16))
            return { 0, 0, 0 };
        return { 0, readLe32(data + o), readLe32(data + o + 4) };
    };
    auto walkLangDir = [&](quint32 langDirRel, quint32 resId, bool isGroup) {
        const quint64 o = rsrcBase + langDirRel;
        if (!has(o, 16))
            return;
        const int total = std::min<int>(readLe16(data + o + 12) + readLe16(data + o + 14), 64);
        if (total <= 0 || !has(o + 16, static_cast<quint64>(total) * 8))
            return;
        const quint32 entryVal = readLe32(data + o + 16 + 4);
        if (entryVal & 0x80000000u)
            return;
        IconDataEntry de = readDataEntry(entryVal);
        de.id = resId;
        if (de.rva == 0 || de.size == 0)
            return;
        if (isGroup)
            groups.push_back(de);
        else if (!icons.contains(resId))
            icons.insert(resId, de);
    };
    auto walkNameDir = [&](quint32 dirRel, bool isGroup) {
        const quint64 o = rsrcBase + dirRel;
        if (!has(o, 16))
            return;
        const int total = std::min<int>(readLe16(data + o + 12) + readLe16(data + o + 14), 256);
        if (!has(o + 16, static_cast<quint64>(total) * 8))
            return;
        for (int i = 0; i < total; ++i) {
            const uchar* ent = data + o + 16 + i * 8;
            const quint32 nameOrId = readLe32(ent);
            const quint32 off = readLe32(ent + 4);
            if (!(off & 0x80000000u))
                continue;
            walkLangDir(off & 0x7FFFFFFFu, nameOrId & 0xFFFFu, isGroup);
        }
    };

    const int rootTotal = std::min<int>(readLe16(data + rsrcBase + 12) + readLe16(data + rsrcBase + 14), 128);
    if (!has(rsrcBase + 16, static_cast<quint64>(rootTotal) * 8))
        return {};
    for (int i = 0; i < rootTotal; ++i) {
        const uchar* ent = data + rsrcBase + 16 + i * 8;
        const quint32 typeId = readLe32(ent);
        const quint32 off = readLe32(ent + 4);
        if (!(off & 0x80000000u))
            continue;
        if (typeId == 3u)
            walkNameDir(off & 0x7FFFFFFFu, false);
        else if (typeId == 14u)
            walkNameDir(off & 0x7FFFFFFFu, true);
    }

    if (groups.isEmpty() || icons.isEmpty())
        return {};

    const IconDataEntry& grp = groups.first();
    const quint64 grpOff = rvaToOff(grp.rva, grp.size);
    if (grpOff == 0 || grp.size < 6)
        return {};
    const quint16 count = readLe16(data + grpOff + 4);
    if (count == 0 || grp.size < 6u + static_cast<quint32>(count) * 14u)
        return {};

    int bestScore = -1;
    IconDataEntry bestIcon{};
    uchar bestHeader[12]{};
    bool found = false;
    for (quint16 i = 0; i < std::min<quint16>(count, 64); ++i) {
        const uchar* e = data + grpOff + 6 + i * 14;
        const quint16 iconId = readLe16(e + 12);
        auto it = icons.constFind(iconId);
        if (it == icons.constEnd())
            continue;
        const int w = (e[0] == 0) ? 256 : e[0];
        const int h = (e[1] == 0) ? 256 : e[1];
        const int bpp = readLe16(e + 6);
        const int dim = std::max(w, h);
        const int sizeScore = (dim >= 64 && dim <= 256) ? (10000 + dim) : dim;
        const int score = sizeScore * 100 + std::min(bpp, 32);
        if (score > bestScore) {
            bestScore = score;
            bestIcon = it.value();
            std::memcpy(bestHeader, e, 12);
            found = true;
        }
    }
    if (!found)
        return {};

    const quint64 iconOff = rvaToOff(bestIcon.rva, bestIcon.size);
    if (iconOff == 0 || bestIcon.size < 16 || bestIcon.size > 4u * 1024u * 1024u)
        return {};

    static const uchar kPngSig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    if (std::memcmp(data + iconOff, kPngSig, 8) == 0)
        return QImage::fromData(data + iconOff, static_cast<int>(bestIcon.size), "PNG");

    QByteArray ico;
    ico.reserve(22 + static_cast<int>(bestIcon.size));
    writeLe16(ico, 0);
    writeLe16(ico, 1);
    writeLe16(ico, 1);
    ico.append(reinterpret_cast<const char*>(bestHeader), 8);
    writeLe32(ico, bestIcon.size);
    writeLe32(ico, 22);
    ico.append(reinterpret_cast<const char*>(data + iconOff), static_cast<int>(bestIcon.size));
    return QImage::fromData(reinterpret_cast<const uchar*>(ico.constData()), ico.size(), "ICO");
}

static bool isIconThumbSuffix(const QString& suffix) {
    static const QSet<QString> kIconExts = {
        QStringLiteral("exe"), QStringLiteral("dll"), QStringLiteral("scr"), QStringLiteral("ocx"),
        QStringLiteral("desktop"), QStringLiteral("apk"),
        QStringLiteral("ico"), QStringLiteral("icns"), QStringLiteral("cur"),
        QStringLiteral("svg"), QStringLiteral("svgz"),
    };
    return kIconExts.contains(suffix.toLower());
}

static QImage extractDesktopEntryIcon(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    bool inDesktopEntry = false;
    QString iconVal;
    int lines = 0;
    while (!f.atEnd() && lines < 256) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        ++lines;
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            if (inDesktopEntry)
                break;
            inDesktopEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (inDesktopEntry && line.startsWith(QLatin1String("Icon="))) {
            iconVal = line.mid(5).trimmed();
            break;
        }
    }
    if (iconVal.isEmpty())
        return {};
    if (iconVal.startsWith(QLatin1Char('/')) && QFileInfo::exists(iconVal)) {
        if (iconVal.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) ||
            iconVal.endsWith(QLatin1String(".svgz"), Qt::CaseInsensitive)) {
            QSvgRenderer renderer(iconVal);
            if (renderer.isValid()) {
                QSize def = renderer.defaultSize();
                if (def.isEmpty())
                    def = QSize(256, 256);
                def.scale(256, 256, Qt::KeepAspectRatio);
                QImage img(def, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                QPainter painter(&img);
                renderer.render(&painter);
                return img;
            }
        }
        QImageReader reader(iconVal);
        reader.setAutoTransform(true);
        QSize orig = reader.size();
        if (orig.isValid() && (orig.width() > 256 || orig.height() > 256)) {
            orig.scale(256, 256, Qt::KeepAspectRatio);
            reader.setScaledSize(orig);
        }
        return reader.read();
    }
    return IconProvider::renderIconImage(iconVal, 256);
}

#ifdef NEST_HAS_LIBARCHIVE
static QByteArray readCurrentArchiveEntryBytes(struct archive* a, qint64 maxBytes) {
    QByteArray out;
    out.reserve(64 * 1024);
    char buf[16384];
    for (;;) {
        const la_ssize_t n = archive_read_data(a, buf, sizeof(buf));
        if (n < 0)
            return {};
        if (n == 0)
            break;
        if (out.size() + n > maxBytes)
            return {};
        out.append(buf, static_cast<qsizetype>(n));
    }
    return out;
}

static QByteArray readArchiveEntryData(struct archive* a, struct archive_entry* e, qint64 maxBytes) {
    if (archive_entry_size_is_set(e) && archive_entry_size(e) > maxBytes)
        return {};
    return readCurrentArchiveEntryBytes(a, maxBytes);
}

static struct archive* openZipArchive(const QString& filePath) {
    struct archive* a = archive_read_new();
    if (!a)
        return nullptr;
    archive_read_support_format_zip(a);
    const QByteArray native = QFile::encodeName(filePath);
    if (archive_read_open_filename(a, native.constData(), 65536) != ARCHIVE_OK) {
        archive_read_free(a);
        return nullptr;
    }
    return a;
}

static QImage extractApkIcon(const QString& filePath) {
    struct archive* a = openZipArchive(filePath);
    if (!a)
        return {};
    struct archive_entry* e = nullptr;
    int scanned = 0;
    int bestScore = -1;
    QByteArray bestBytes;
    while (scanned < 2048 && archive_read_next_header(a, &e) == ARCHIVE_OK) {
        ++scanned;
        const QString p = QString::fromUtf8(archive_entry_pathname_utf8(e)).toLower();
        if (!p.startsWith(QLatin1String("res/")) || !p.endsWith(QLatin1String(".png")))
            continue;
        if (!p.contains(QLatin1String("mipmap")) && !p.contains(QLatin1String("drawable")))
            continue;
        if (p.contains(QLatin1String("background")) || p.contains(QLatin1String("monochrome")) ||
            p.contains(QLatin1String("foreground")) || p.contains(QLatin1String("splash"))) {
            continue;
        }
        const bool isLauncher = p.contains(QLatin1String("ic_launcher"));
        const bool isIcon = isLauncher || p.contains(QLatin1String("icon"));
        if (!isIcon)
            continue;
        int densityScore = 10;
        if (p.contains(QLatin1String("xxxhdpi"))) densityScore = 60;
        else if (p.contains(QLatin1String("xxhdpi"))) densityScore = 50;
        else if (p.contains(QLatin1String("xhdpi"))) densityScore = 40;
        else if (p.contains(QLatin1String("hdpi"))) densityScore = 30;
        else if (p.contains(QLatin1String("mdpi"))) densityScore = 20;
        const qint64 sz = archive_entry_size_is_set(e) ? archive_entry_size(e) : 0;
        if (sz > 2 * 1024 * 1024)
            continue;
        const int score = (isLauncher ? 1000 : 0) + densityScore + static_cast<int>(std::min<qint64>(sz / 1024, 99));
        if (score > bestScore) {
            const QByteArray bytes = readArchiveEntryData(a, e, 2 * 1024 * 1024);
            if (!bytes.isEmpty()) {
                bestScore = score;
                bestBytes = bytes;
            }
        }
    }
    archive_read_free(a);
    QImage img;
    if (!bestBytes.isEmpty())
        img.loadFromData(bestBytes, "PNG");
    return img;
}
#endif // NEST_HAS_LIBARCHIVE

static QImage roundThumbImage(const QImage& src, int squarePx) {
    if (src.isNull() || src.width() <= 0 || src.height() <= 0)
        return src;
    // Center-crop to square so rectangular photos/videos get uniform rounded corners under PreserveAspectCrop
    const int side = std::min(src.width(), src.height());
    const int cx = (src.width() - side) / 2;
    const int cy = (src.height() - side) / 2;
    QImage sq = (src.width() == src.height()) ? src : src.copy(cx, cy, side, side);
    const int outPx = squarePx > 0 ? squarePx : std::max(16, side);
    if (sq.width() != outPx || sq.height() != outPx)
        sq = sq.scaled(outPx, outPx, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage out(sq.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const qreal r = std::max<qreal>(2.0, outPx * 0.20);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QBrush(sq));
    p.drawRoundedRect(QRectF(0, 0, sq.width(), sq.height()), r, r);
    p.end();
    return out;
}

static int bucketTargetPx(const QSize& req) {
    const int raw = std::max(req.width(), req.height());
    if (raw <= 112)
        return 96;
    if (raw <= 192)
        return 160;
    return 256;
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

    explicit ThumbResponse(QString path, QString cacheKey, QSize requestedSize, bool roundSquare, QThreadPool* pool,
        QThreadPool* diskPool, int lifoPriority, std::shared_ptr<ThumbnailProvider::CacheStore> store)
        : m_path(std::move(path))
        , m_cacheKey(std::move(cacheKey))
        , m_requestedSize(requestedSize)
        , m_cancelled(std::make_shared<std::atomic_bool>(false))
        , m_pool(pool)
        , m_diskPool(diskPool)
        , m_store(std::move(store)) {
        auto* task = QRunnable::create([this, cancelled = m_cancelled, path = m_path, cacheKey = m_cacheKey,
                                        req = m_requestedSize, roundSquare, diskPool = m_diskPool, store = m_store]() {
            if (cancelled->load()) {
                finish(QImage(), QStringLiteral("Cancelled"));
                return;
            }
            QString pendingCacheFile;
            QByteArray pendingUri;
            qint64 pendingMtime = 0;
            QImage pendingToCache;
            QImage img = loadOrGenerate(path, req, roundSquare, *cancelled, &pendingCacheFile, &pendingUri, &pendingMtime, &pendingToCache);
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
                if (!pendingCacheFile.isEmpty() && !pendingToCache.isNull() && diskPool) {
                    diskPool->start([pendingCacheFile, pendingUri, pendingMtime, pendingToCache]() {
                        const QString cacheDir = QFileInfo(pendingCacheFile).absolutePath();
                        QDir().mkpath(cacheDir);
                        QTemporaryFile cacheTmp(cacheDir + QStringLiteral("/.tmp_XXXXXX.png"));
                        if (cacheTmp.open()) {
                            QImage tagged = pendingToCache;
                            tagged.setText(QStringLiteral("Thumb::URI"), QString::fromLatin1(pendingUri));
                            tagged.setText(QStringLiteral("Thumb::MTime"), QString::number(pendingMtime));
                            if (tagged.save(&cacheTmp, "PNG")) {
                                const QString tmpPath = cacheTmp.fileName();
                                cacheTmp.setAutoRemove(false);
                                cacheTmp.close();
                                QFile::remove(pendingCacheFile);
                                if (!QFile::rename(tmpPath, pendingCacheFile))
                                    QFile::remove(tmpPath);
                            }
                        }
                    }, -10);
                }
            }
        });
        pool->start(task, lifoPriority);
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

    static QImage loadOrGenerate(const QString& path, const QSize& req, bool roundSquare, const std::atomic_bool& cancelled,
        QString* outCacheFile, QByteArray* outUri, qint64* outMtime, QImage* outToCache) {
        const QFileInfo fi(path);
        if (!fi.exists() || fi.isDir() || fi.size() <= 0)
            return {};

        const int targetPx = bucketTargetPx(req);
        const QString suffix = fi.suffix().toLower();
        const bool isIconThumb = isIconThumbSuffix(suffix);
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
                if (!cached.isNull()) {
                    if (roundSquare && !isIconThumb)
                        return roundThumbImage(cached, targetPx);
                    return scaleKeepingAspect(cached, targetPx);
                }
            }
        }

        if (cancelled.load())
            return {};

        static const QSet<QString> kImgExts = {
            QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp"),
            QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("tif"), QStringLiteral("tiff"),
            QStringLiteral("avif"), QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("jxl"),
            QStringLiteral("ico"), QStringLiteral("icns"), QStringLiteral("cur")
        };
        static const QSet<QString> kVidExts = {
            QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("mov"),
            QStringLiteral("avi"), QStringLiteral("wmv"), QStringLiteral("flv"), QStringLiteral("m4v"),
            QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("3gp"), QStringLiteral("ts")
        };
        static const QSet<QString> kAudioExts = {
            QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"),
            QStringLiteral("opus"), QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac"),
            QStringLiteral("alac"), QStringLiteral("wma"), QStringLiteral("aiff")
        };

        QString mime;
        QImage result;
        bool shouldRound = !isIconThumb;

        if (suffix == QLatin1String("exe") || suffix == QLatin1String("dll") ||
            suffix == QLatin1String("scr") || suffix == QLatin1String("ocx")) {
            result = extractPeExeIcon(fi.filePath());
        } else if (suffix == QLatin1String("desktop")) {
            result = extractDesktopEntryIcon(fi.filePath());
#ifdef NEST_HAS_LIBARCHIVE
        } else if (suffix == QLatin1String("apk")) {
            result = extractApkIcon(fi.filePath());
#endif
        } else if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz")) {
            shouldRound = false;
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
        } else if (kImgExts.contains(suffix)) {
            if (fi.size() > 150LL * 1024 * 1024)
                return {};
            QImageReader reader(fi.filePath());
            reader.setAutoTransform(true);
            QSize orig = reader.size();
            if (orig.isValid() && (orig.width() > 256 || orig.height() > 256)) {
                orig.scale(256, 256, Qt::KeepAspectRatio);
                reader.setScaledSize(orig);
            }
            result = reader.read();
        } else if (kVidExts.contains(suffix)) {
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
            if (result.isNull() && !cancelled.load()) {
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
        } else if (kAudioExts.contains(suffix)) {
            result = extractAudioCoverArt(fi.filePath(), suffix);
        } else {
            QMimeDatabase mimeDb;
            mime = mimeDb.mimeTypeForFile(fi, QMimeDatabase::MatchDefault).name();
            if (mime.startsWith(QLatin1String("image/"))) {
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
            } else if (mime.startsWith(QLatin1String("audio/"))) {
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
        }

        if (result.isNull() && !cancelled.load() && !isIconThumb) {
            if (mime.isEmpty()) {
                QMimeDatabase mimeDb;
                mime = mimeDb.mimeTypeForFile(fi, QMimeDatabase::MatchDefault).name();
            }
            result = PluginManager::instance()->generateThumbnail(fi.filePath(), mime, 256);
        }

        if (result.isNull() || cancelled.load())
            return {};

        const QImage toCache = scaleKeepingAspect(result, 256);
        if (outCacheFile && outUri && outMtime && outToCache) {
            *outCacheFile = cacheFile;
            *outUri = fileUri;
            *outMtime = mtimeSec;
            *outToCache = toCache;
        }

        if (roundSquare && shouldRound)
            return roundThumbImage(result, targetPx);
        return scaleKeepingAspect(toCache, targetPx);
    }

    QString m_path;
    QString m_cacheKey;
    QSize m_requestedSize;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    QThreadPool* m_pool = nullptr;
    QThreadPool* m_diskPool = nullptr;
    std::shared_ptr<ThumbnailProvider::CacheStore> m_store;
    QImage m_image;
    QString m_error;
};

} // namespace

ThumbnailProvider::ThumbnailProvider()
    : m_store(sharedThumbStore()) {
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount(), 4, 8));
    m_diskPool.setMaxThreadCount(2);
}

ThumbnailProvider::~ThumbnailProvider() {
    m_pool.waitForDone(1500);
    m_diskPool.waitForDone(1000);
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
    bool roundSquare = false;
    if (qIdx >= 0) {
        const QUrlQuery q(id.mid(qIdx + 1));
        roundSquare = (q.queryItemValue(QStringLiteral("r")) == QLatin1String("1"));
    }
    const int targetPx = bucketTargetPx(requestedSize);
    const QString cacheKey = id + QLatin1Char('@') + QString::number(targetPx);

    if (m_store) {
        QMutexLocker lock(&m_store->mutex);
        if (const QImage* cached = m_store->memCache.object(cacheKey))
            return new ThumbResponse(*cached, QString());
        if (m_store->missCache.contains(cacheKey))
            return new ThumbResponse(QImage(), QStringLiteral("Unavailable"));
    }

    const int lifoPrio = m_lifoSeq.fetch_add(1, std::memory_order_relaxed);
    return new ThumbResponse(decodedPath, cacheKey, requestedSize, roundSquare, &m_pool, &m_diskPool, lifoPrio, m_store);
}

} // namespace nest::core
