#include "filemodel.hpp"

#include <qcollator.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qhash.h>
#include <qimagereader.h>
#include <qmimedatabase.h>
#include <qmimetype.h>
#include <qpointer.h>
#include <qregularexpression.h>
#include <qstandardpaths.h>
#include <qthreadpool.h>
#include <qurl.h>
#include <qxmlstream.h>

#include <algorithm>
#include <dirent.h>

#include "appcontroller.hpp"
#include "archivehelper.hpp"
#include "formatutils.hpp"
#include "i18n.hpp"
#include "pluginmanager.hpp"
#include "trashhelper.hpp"

namespace nest::core {

namespace {

uint8_t probeDirChildren(const QString& path) {
    if (path == QLatin1String("/proc") || path.startsWith(QLatin1String("/proc/")) ||
        path == QLatin1String("/sys") || path.startsWith(QLatin1String("/sys/")) ||
        path == QLatin1String("/dev") || path.startsWith(QLatin1String("/dev/"))) {
        return 0x01;
    }
    const QByteArray encoded = QFile::encodeName(path);
    DIR* dir = ::opendir(encoded.constData());
    if (!dir)
        return 0;
    uint8_t flags = 0;
    while (const struct dirent* ent = ::readdir(dir)) {
        const char* dname = ent->d_name;
        if (dname[0] == '.') {
            if (dname[1] == '\0' || (dname[1] == '.' && dname[2] == '\0'))
                continue;
            flags |= 0x02;
        } else {
            flags |= 0x01;
            break;
        }
    }
    ::closedir(dir);
    return flags;
}

bool isVisualMediaEntry(const QString& mime, const QString& suffix) {
    if (mime.startsWith(QLatin1String("image/")) || mime.startsWith(QLatin1String("video/")))
        return true;
    static const QSet<QString> kVisualExts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp"),
        QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("svg"), QStringLiteral("avif"),
        QStringLiteral("heic"), QStringLiteral("tiff"), QStringLiteral("tif"), QStringLiteral("jxl"),
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"), QStringLiteral("mov"),
        QStringLiteral("avi"), QStringLiteral("m4v"), QStringLiteral("wmv"), QStringLiteral("flv"),
    };
    return kVisualExts.contains(suffix.toLower());
}

bool isAudioMediaEntry(const QString& mime, const QString& suffix) {
    if (mime.startsWith(QLatin1String("audio/")))
        return true;
    static const QSet<QString> kAudioExts = {
        QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("ogg"), QStringLiteral("oga"),
        QStringLiteral("opus"), QStringLiteral("wav"), QStringLiteral("m4a"), QStringLiteral("aac"),
        QStringLiteral("alac"), QStringLiteral("wma"), QStringLiteral("aiff"),
    };
    return kAudioExts.contains(suffix.toLower());
}

bool isMimeThumbnailable(const QString& mime, const QString& suffix) {
    if (mime.startsWith(QLatin1String("image/")) || mime.startsWith(QLatin1String("video/")) ||
        isAudioMediaEntry(mime, suffix) || mime == QLatin1String("application/pdf")) {
        return true;
    }
    static const QSet<QString> kExts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("webp"),
        QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("svg"), QStringLiteral("svgz"),
        QStringLiteral("avif"), QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("jxl"),
        QStringLiteral("tiff"), QStringLiteral("tif"), QStringLiteral("ico"), QStringLiteral("icns"),
        QStringLiteral("cur"), QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"),
        QStringLiteral("mov"), QStringLiteral("avi"), QStringLiteral("pdf"),
        QStringLiteral("exe"), QStringLiteral("dll"), QStringLiteral("scr"), QStringLiteral("ocx"),
        QStringLiteral("desktop"), QStringLiteral("apk"),
    };
    if (kExts.contains(suffix.toLower()))
        return true;
    return PluginManager::instance()->hasThumbnailerFor(mime, suffix);
}

bool isPartialDownloadSuffix(const QString& lowSuffix) {
    static const QSet<QString> kPartialExts = {
        QStringLiteral("crdownload"), QStringLiteral("part"), QStringLiteral("download"),
        QStringLiteral("opdownload"), QStringLiteral("aria2"), QStringLiteral("filepart"),
    };
    return kPartialExts.contains(lowSuffix);
}

QHash<QString, QString> buildStdPlaceIcons() {
    QHash<QString, QString> map;
    const QString home = QDir::cleanPath(QDir::homePath());
    if (!home.isEmpty())
        map.insert(home, QStringLiteral("user-home"));
    auto add = [&map](const char* id, const QString& icon) {
        const QString sp = AppController::resolveStandardPlacePath(QLatin1String(id));
        if (!sp.isEmpty())
            map.insert(QDir::cleanPath(sp), icon);
    };
    add("desktop", QStringLiteral("folder-desktop"));
    add("documents", QStringLiteral("folder-documents"));
    add("downloads", QStringLiteral("folder-downloads"));
    add("music", QStringLiteral("folder-music"));
    add("pictures", QStringLiteral("folder-pictures"));
    add("videos", QStringLiteral("folder-videos"));
    add("public", QStringLiteral("folder-publicshare"));
    add("templates", QStringLiteral("folder-templates"));
    return map;
}

FileEntry buildEntry(const QFileInfo& fi, const QMimeDatabase& mimeDb,
    const QHash<QString, QString>& stdPlaceIcons, bool probeChildren = true,
    bool isTrashEntry = false, const QString& origPath = QString(),
    const QString& tName = QString(), const QDateTime& delDate = QDateTime()) {
    FileEntry e;
    e.name = fi.fileName();
    e.path = fi.filePath();
    e.isSymlink = fi.isSymLink();
    e.symlinkTarget = e.isSymlink ? fi.symLinkTarget() : QString();
    // Follow symlink for isDir classification on local filesystem? Standard file managers treat symlink-to-dir as navigable dir.
    e.isDir = fi.isDir();
    e.suffix = e.isDir ? QString() : fi.suffix();
    e.isHidden = fi.isHidden() || e.name.startsWith(QLatin1Char('.'));
    e.size = e.isDir ? 0 : fi.size();
    e.formattedSize = e.isDir ? QString() : formatBytes(e.size);
    e.modified = isTrashEntry && delDate.isValid() ? delDate : fi.lastModified();
    e.formattedDate = formatDateTime(e.modified);
    e.isExecutable = !e.isDir && fi.isExecutable();
    e.originalPath = origPath;
    e.trashName = tName;

    if (e.isDir) {
        e.mimeType = QStringLiteral("inode/directory");
        e.mimeDescription = I18n::instance()->tr(QStringLiteral("folder"));
        const QString clean = QDir::cleanPath(fi.filePath());
        const auto stdIt = stdPlaceIcons.constFind(clean);
        if (stdIt != stdPlaceIcons.constEnd()) {
            e.iconName = stdIt.value();
        } else if (e.isSymlink) {
            e.iconName = QStringLiteral("folder-symlink");
        } else if (QFileInfo::exists(fi.filePath() + QStringLiteral("/.git"))) {
            e.iconName = QStringLiteral("folder-git");
        } else {
            e.iconName = QStringLiteral("inode-directory");
        }
        e.isThumbnailable = false;
        e.childFlags = (!isTrashEntry && probeChildren) ? probeDirChildren(fi.filePath()) : 0;
    } else {
        static const QSet<QString> kDownloadPartExts = {
            QStringLiteral("part"), QStringLiteral("crdownload"), QStringLiteral("tmp"),
            QStringLiteral("download"), QStringLiteral("aria2"),
        };
        const QFileInfo mimeFi = (e.isSymlink && !e.symlinkTarget.isEmpty() && QFileInfo::exists(e.symlinkTarget))
            ? QFileInfo(e.symlinkTarget)
            : fi;
        const QString targetSuffix = mimeFi.suffix();
        const QString lowSuffix = (e.suffix.isEmpty() ? targetSuffix : e.suffix).toLower();
        QMimeType mt;
        if (!e.suffix.isEmpty())
            mt = mimeDb.mimeTypeForFile(e.name, QMimeDatabase::MatchExtension);
        if ((!mt.isValid() || mt.isDefault()) && !targetSuffix.isEmpty())
            mt = mimeDb.mimeTypeForFile(mimeFi.fileName(), QMimeDatabase::MatchExtension);
        if ((!mt.isValid() || mt.isDefault()) && !kDownloadPartExts.contains(lowSuffix))
            mt = mimeDb.mimeTypeForFile(mimeFi, QMimeDatabase::MatchDefault);
        if (!mt.isValid())
            mt = mimeDb.mimeTypeForName(QStringLiteral("application/octet-stream"));
        e.mimeType = mt.name();
        e.mimeDescription = mt.comment().isEmpty() ? e.mimeType : mt.comment();
        e.iconName = mt.iconName();
        if (e.iconName.isEmpty())
            e.iconName = mt.genericIconName();
        if (e.iconName.isEmpty())
            e.iconName = QStringLiteral("application-x-generic");
        e.isPartialDownload = !isTrashEntry && isPartialDownloadSuffix(lowSuffix);
        if (e.isPartialDownload) {
            e.iconName = QStringLiteral("application-x-partial-download");
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            const qint64 modMs = e.modified.isValid() ? e.modified.toMSecsSinceEpoch() : 0;
            e.isDownloadingActively = (modMs > 0 && (nowMs - modMs) <= 3000);
            e.lastGrowthMs = e.isDownloadingActively ? nowMs : modMs;
            e.isThumbnailable = false;
        } else {
            if (lowSuffix == QLatin1String("exe"))
                e.iconName = QStringLiteral("application-x-ms-dos-executable");
            e.isThumbnailable = !isTrashEntry && isMimeThumbnailable(e.mimeType, lowSuffix);
        }
    }
    return e;
}

FileEntry buildArchiveFileEntry(const ArchiveItemEntry& ae, const QMimeDatabase& mimeDb) {
    FileEntry e;
    e.name = ae.name;
    e.path = ae.uri;
    e.isDir = ae.isDir;
    e.isSymlink = ae.isSymlink;
    e.isEncrypted = ae.isEncrypted;
    e.isHidden = ae.name.startsWith(QLatin1Char('.'));
    e.size = ae.isDir ? 0 : std::max<qint64>(0, ae.size);
    e.formattedSize = ae.isDir ? QString() : formatBytes(e.size);
    e.modified = ae.modified;
    e.formattedDate = ae.modified.isValid() ? formatDateTime(ae.modified) : QString();
    e.isThumbnailable = false;

    if (e.isDir) {
        e.mimeType = QStringLiteral("inode/directory");
        e.mimeDescription = I18n::instance()->tr(QStringLiteral("folder"));
        e.iconName = QStringLiteral("inode-directory");
    } else {
        const QFileInfo virt(ae.name);
        e.suffix = virt.suffix();
        const QMimeType mt = mimeDb.mimeTypeForFile(ae.name, QMimeDatabase::MatchExtension);
        e.mimeType = mt.name();
        e.mimeDescription = mt.comment().isEmpty() ? e.mimeType : mt.comment();
        e.iconName = mt.iconName();
        if (e.iconName.isEmpty())
            e.iconName = mt.genericIconName();
        if (e.iconName.isEmpty())
            e.iconName = QStringLiteral("application-x-generic");
    }
    return e;
}

QList<FileEntry> loadRecentEntries(
    const QString& xbelOverride, const QMimeDatabase& mimeDb, const std::atomic_bool& cancelled) {
    QHash<QString, QDateTime> recentMap;
    auto recordCandidate = [&recentMap](const QString& rawPath, const QDateTime& ts) {
        const QString clean = QDir::cleanPath(rawPath);
        if (clean.isEmpty())
            return;
        auto it = recentMap.find(clean);
        if (it == recentMap.end()) {
            recentMap.insert(clean, ts);
        } else if (ts.isValid() && (!it.value().isValid() || ts > it.value())) {
            it.value() = ts;
        }
    };

    const QString xbelPath = xbelOverride.isEmpty()
                                 ? (QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                                    QStringLiteral("/recently-used.xbel"))
                                 : xbelOverride;

    QFile xbelFile(xbelPath);
    if (xbelFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QXmlStreamReader xml(&xbelFile);
        while (!xml.atEnd()) {
            if (cancelled.load())
                return {};
            xml.readNext();
            if (xml.isStartElement() && xml.name() == QLatin1String("bookmark")) {
                const QString href = xml.attributes().value(QLatin1String("href")).toString();
                const QUrl u(href);
                if (!u.isLocalFile())
                    continue;
                const QString localPath = u.toLocalFile();
                const QDateTime modDt =
                    QDateTime::fromString(xml.attributes().value(QLatin1String("modified")).toString(), Qt::ISODate);
                const QDateTime visDt =
                    QDateTime::fromString(xml.attributes().value(QLatin1String("visited")).toString(), Qt::ISODate);
                QDateTime best = modDt;
                if (visDt.isValid() && (!best.isValid() || visDt > best))
                    best = visDt;
                recordCandidate(localPath, best);
            }
        }
    }

    if (xbelOverride.isEmpty()) {
        const QDateTime now = QDateTime::currentDateTime();
        const QDateTime cutoff = now.addDays(-30);
        const QDateTime futureCap = now.addDays(1);

        static const QSet<QString> kSkipDirs = {
            QStringLiteral(".git"), QStringLiteral("node_modules"), QStringLiteral(".cache"),
            QStringLiteral("build"), QStringLiteral(".venv"), QStringLiteral("__pycache__"),
        };

        auto scanDirShallow = [&](const QString& root, int maxDepth, auto& self) -> void {
            if (cancelled.load() || root.isEmpty() || !QFileInfo::exists(root))
                return;
            QDir dir(root);
            const QFileInfoList children =
                dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
            for (const QFileInfo& fi : children) {
                if (cancelled.load())
                    return;
                const QString name = fi.fileName();
                if (name.startsWith(QLatin1Char('.')))
                    continue;
                if (fi.isDir()) {
                    if (maxDepth > 0 && !kSkipDirs.contains(name))
                        self(fi.filePath(), maxDepth - 1, self);
                } else {
                    const QDateTime mtime = fi.lastModified();
                    if (mtime.isValid() && mtime >= cutoff && mtime <= futureCap)
                        recordCandidate(fi.filePath(), mtime);
                }
            }
        };

        const QStringList xdgDirs = {
            QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
            QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
            QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
            QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
        };
        QSet<QString> scannedRoots;
        for (const QString& d : xdgDirs) {
            const QString clean = QDir::cleanPath(d);
            if (!clean.isEmpty() && clean != QDir::cleanPath(QDir::homePath()) && !scannedRoots.contains(clean)) {
                scannedRoots.insert(clean);
                scanDirShallow(clean, 1, scanDirShallow); // root + depth 1 => depth <= 2
            }
        }
        scanDirShallow(QDir::homePath(), 0, scanDirShallow); // top-level files of Home
    }

    struct Candidate {
        QFileInfo fi;
        QDateTime recency;
    };
    QList<Candidate> valid;
    valid.reserve(recentMap.size());

    for (auto it = recentMap.constBegin(); it != recentMap.constEnd(); ++it) {
        if (cancelled.load())
            return {};
        const QFileInfo fi(it.key());
        if (!fi.exists() || fi.isDir())
            continue;
        QDateTime ts = it.value();
        if (!ts.isValid() || (fi.lastModified().isValid() && fi.lastModified() > ts))
            ts = fi.lastModified();
        valid.append({ fi, ts });
    }

    std::sort(valid.begin(), valid.end(), [](const Candidate& a, const Candidate& b) {
        return a.recency > b.recency;
    });

    constexpr int kMaxRecent = 200;
    if (valid.size() > kMaxRecent)
        valid.resize(kMaxRecent);

    const QHash<QString, QString> stdPlaceIcons = buildStdPlaceIcons();
    QList<FileEntry> out;
    out.reserve(valid.size());
    for (const Candidate& c : valid) {
        if (cancelled.load())
            return {};
        FileEntry e = buildEntry(c.fi, mimeDb, stdPlaceIcons, false);
        if (c.recency.isValid()) {
            e.modified = c.recency;
            e.formattedDate = formatDateTime(c.recency);
        }
        out.append(std::move(e));
    }
    return out;
}

bool entryMatchesFilterExtensions(const FileEntry& e, const QStringList& exts) {
    if (exts.isEmpty() || e.isDir)
        return true;
    const QString lowName = e.name.toLower();
    const QString lowSfx = e.suffix.toLower();
    for (const QString& raw : exts) {
        QString ext = raw.trimmed().toLower();
        if (ext == QLatin1String("*") || ext == QLatin1String("*.*"))
            return true;
        if (ext.startsWith(QLatin1String("glob:"))) {
            const QString pat = ext.mid(5).trimmed();
            if (pat == QLatin1String("*") || pat == QLatin1String("*.*"))
                return true;
            const QRegularExpression re = QRegularExpression::fromWildcard(pat, Qt::CaseInsensitive);
            if (re.isValid() && re.match(e.name).hasMatch())
                return true;
            continue;
        }
        while (ext.startsWith(QLatin1Char('*')) || ext.startsWith(QLatin1Char('.')))
            ext.remove(0, 1);
        if (ext.isEmpty())
            continue;
        if (lowSfx == ext || lowName.endsWith(QLatin1Char('.') + ext))
            return true;
    }
    return false;
}

bool fileEntriesEqual(const FileEntry& a, const FileEntry& b) {
    return a.name == b.name && a.path == b.path && a.suffix == b.suffix
        && a.size == b.size && a.formattedSize == b.formattedSize
        && a.modified == b.modified && a.formattedDate == b.formattedDate
        && a.isDir == b.isDir && a.isSymlink == b.isSymlink
        && a.symlinkTarget == b.symlinkTarget && a.isHidden == b.isHidden
        && a.isExecutable == b.isExecutable && a.isEncrypted == b.isEncrypted
        && a.mimeType == b.mimeType && a.mimeDescription == b.mimeDescription
        && a.iconName == b.iconName && a.isThumbnailable == b.isThumbnailable
        && a.originalPath == b.originalPath && a.trashName == b.trashName
        && a.treeDepth == b.treeDepth;
}

} // namespace

FileModel::FileModel(QObject* parent)
    : QAbstractListModel(parent) {
    m_watchDebounce.setSingleShot(true);
    m_watchDebounce.setInterval(400);
    connect(&m_watchDebounce, &QTimer::timeout, this, [this]() {
        if (m_loadInFlight) {
            m_reloadPending = true;
            return;
        }
        m_incrementalReload = true;
        startLoad(false);
    });

    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() { m_watchDebounce.start(); });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() { m_watchDebounce.start(); });

    m_loadingDelay.setSingleShot(true);
    m_loadingDelay.setInterval(150);
    connect(&m_loadingDelay, &QTimer::timeout, this, [this]() {
        if (m_pendingLoadingFlag && !m_loading) {
            m_loading = true;
            emit loadingChanged();
        }
    });

    connect(I18n::instance(), &I18n::languageChanged, this, [this]() {
        const QString folderLabel = I18n::instance()->tr(QStringLiteral("folder"));
        for (FileEntry& e : m_allEntries) {
            if (e.isDir)
                e.mimeDescription = folderLabel;
        }
        for (FileEntry& e : m_visible) {
            if (e.isDir)
                e.mimeDescription = folderLabel;
        }
        if (!m_visible.isEmpty())
            emit dataChanged(index(0, 0), index(static_cast<int>(m_visible.size()) - 1, 0), { MimeDescriptionRole, DisplayNameRole, BaseNameRole });
        emit selectionChanged();
    });

    m_partialPollTimer.setInterval(1000);
    m_partialPollTimer.setSingleShot(false);
    connect(&m_partialPollTimer, &QTimer::timeout, this, &FileModel::pollPartialDownloads);
    connect(&m_partialWatcher, &QFileSystemWatcher::fileChanged, this, &FileModel::onPartialFileChanged);
}

FileModel::~FileModel() {
    if (m_cancelFlag)
        m_cancelFlag->store(true);
    if (m_dirSizeCancel)
        m_dirSizeCancel->store(true);
}

int FileModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid())
        return 0;
    return static_cast<int>(m_visible.size());
}

QVariant FileModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visible.size())
        return {};

    const FileEntry& e = m_visible.at(index.row());
    switch (role) {
    case NameRole:
        return e.name;
    case DisplayNameRole:
        return m_showFileExtensions ? e.name : stripExtension(e.name, e.isDir);
    case BaseNameRole:
        return stripExtension(e.name, e.isDir);
    case ExtensionRole: {
        if (!m_showFileExtensions || e.isDir)
            return QString();
        const QString stem = stripExtension(e.name, false);
        return (stem.size() < e.name.size()) ? e.name.mid(stem.size()) : QString();
    }
    case PathRole:
        return e.path;
    case SuffixRole:
        return e.suffix;
    case SizeRole:
        return e.size;
    case FormattedSizeRole:
        return e.formattedSize;
    case ModifiedRole:
        return e.modified;
    case FormattedDateRole:
        return e.formattedDate;
    case IsDirRole:
        return e.isDir;
    case IsSymlinkRole:
        return e.isSymlink;
    case SymlinkTargetRole:
        return e.symlinkTarget;
    case IsHiddenRole:
        return e.isHidden;
    case IsExecutableRole:
        return e.isExecutable;
    case MimeTypeRole:
        return e.mimeType;
    case MimeDescriptionRole:
        return e.mimeDescription;
    case IconNameRole:
        return e.iconName;
    case IsThumbnailableRole:
        return e.isThumbnailable;
    case IsPartialDownloadRole:
        return e.isPartialDownload;
    case IsDownloadingActivelyRole:
        return e.isDownloadingActively;
    case SelectedRole:
        return m_selectedPaths.contains(e.path);
    case OriginalPathRole:
        return e.originalPath;
    case TrashNameRole:
        return e.trashName;
    case IsEncryptedRole:
        return e.isEncrypted;
    case TreeDepthRole:
        return e.treeDepth;
    case IsExpandedRole:
        return e.isDir && m_expandedPaths.contains(e.path);
    case HasChildrenRole:
        return e.isDir && !isTrash() && !isRecent() && !isArchive() &&
               (m_expandedPaths.contains(e.path) ||
                (m_showHidden ? (e.childFlags != 0) : ((e.childFlags & 0x01) != 0)));
    case GroupFirstRole: {
        const int row = index.row();
        if (row <= 0)
            return true;
        if (!m_treeEnabled || isTrash() || isArchive())
            return false;
        const FileEntry& prev = m_visible.at(row - 1);
        const bool prevExpanded = prev.isDir && m_expandedPaths.contains(prev.path);
        if (prevExpanded)
            return true;
        return e.treeDepth != prev.treeDepth;
    }
    case GroupLastRole: {
        const int row = index.row();
        const int last = static_cast<int>(m_visible.size()) - 1;
        if (row >= last)
            return true;
        if (!m_treeEnabled || isTrash() || isArchive())
            return false;
        const bool curExpanded = e.isDir && m_expandedPaths.contains(e.path);
        if (curExpanded)
            return true;
        const FileEntry& next = m_visible.at(row + 1);
        return e.treeDepth != next.treeDepth;
    }
    case SelectedPrevRole: {
        const int row = index.row();
        if (row <= 0 || !m_selectedPaths.contains(e.path))
            return false;
        const FileEntry& prev = m_visible.at(row - 1);
        if (!m_selectedPaths.contains(prev.path))
            return false;
        if (m_treeEnabled && !isTrash() && !isArchive()) {
            const bool prevExpanded = prev.isDir && m_expandedPaths.contains(prev.path);
            if (prevExpanded || e.treeDepth != prev.treeDepth)
                return false;
        }
        return true;
    }
    case SelectedNextRole: {
        const int row = index.row();
        const int last = static_cast<int>(m_visible.size()) - 1;
        if (row >= last || !m_selectedPaths.contains(e.path))
            return false;
        if (m_treeEnabled && !isTrash() && !isArchive()) {
            const bool curExpanded = e.isDir && m_expandedPaths.contains(e.path);
            if (curExpanded)
                return false;
            const FileEntry& next = m_visible.at(row + 1);
            if (e.treeDepth != next.treeDepth)
                return false;
        }
        return m_selectedPaths.contains(m_visible.at(row + 1).path);
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> FileModel::roleNames() const {
    return {
        { NameRole, "name" },
        { DisplayNameRole, "displayName" },
        { BaseNameRole, "baseName" },
        { ExtensionRole, "extension" },
        { PathRole, "path" },
        { SuffixRole, "suffix" },
        { SizeRole, "size" },
        { FormattedSizeRole, "formattedSize" },
        { ModifiedRole, "modified" },
        { FormattedDateRole, "formattedDate" },
        { IsDirRole, "isDir" },
        { IsSymlinkRole, "isSymlink" },
        { SymlinkTargetRole, "symlinkTarget" },
        { IsHiddenRole, "isHidden" },
        { IsExecutableRole, "isExecutable" },
        { MimeTypeRole, "mimeType" },
        { MimeDescriptionRole, "mimeDescription" },
        { IconNameRole, "iconName" },
        { IsThumbnailableRole, "isThumbnailable" },
        { SelectedRole, "selected" },
        { OriginalPathRole, "originalPath" },
        { TrashNameRole, "trashName" },
        { IsEncryptedRole, "isEncrypted" },
        { TreeDepthRole, "treeDepth" },
        { IsExpandedRole, "isExpanded" },
        { HasChildrenRole, "hasChildren" },
        { GroupFirstRole, "isGroupFirst" },
        { GroupLastRole, "isGroupLast" },
        { SelectedPrevRole, "selectedPrev" },
        { SelectedNextRole, "selectedNext" },
        { IsPartialDownloadRole, "isPartialDownload" },
        { IsDownloadingActivelyRole, "isDownloadingActively" },
    };
}

bool FileModel::isArchive() const {
    return ArchiveHelper::isArchiveUri(m_path);
}

QString FileModel::archiveFilePath() const {
    const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(m_path);
    return parts.valid ? parts.archivePath : QString();
}

void FileModel::setFilterExtensions(const QStringList& extensions) {
    QStringList norm;
    norm.reserve(extensions.size());
    for (const QString& e : extensions) {
        const QString s = e.trimmed().toLower();
        if (!s.isEmpty())
            norm.append(s);
    }
    if (m_filterExtensions == norm)
        return;
    m_filterExtensions = norm;
    emit filterExtensionsChanged();
    applyFilterAndSort();
}

void FileModel::setArchivePasswordAndReload(const QString& password) {
    const QString arcPath = archiveFilePath();
    if (arcPath.isEmpty())
        return;
    ArchiveHelper::setArchivePassword(arcPath, password);
    if (m_archiveNeedsPassword) {
        m_archiveNeedsPassword = false;
        emit archiveNeedsPasswordChanged();
    }
    startLoad();
}

void FileModel::setPath(const QString& path) {
    QString normalized = path.trimmed();
    if (normalized.isEmpty()) {
        normalized = QDir::homePath();
    } else if (normalized == QLatin1String("trash://") || normalized == QLatin1String("trash:///")) {
        normalized = QStringLiteral("trash:///");
    } else if (normalized == QLatin1String("recent://") || normalized == QLatin1String("recent:///")) {
        normalized = QStringLiteral("recent:///");
    } else if (ArchiveHelper::isArchiveUri(normalized)) {
        const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(normalized);
        normalized = parts.valid ? ArchiveHelper::makeArchiveUri(parts.archivePath, parts.innerPath) : normalized;
    } else if (normalized.contains(QStringLiteral("://"))) {
        const QString sch = QUrl(normalized).scheme().toLower();
        if (!PluginManager::instance()->handlesVfsScheme(sch))
            normalized = QDir::cleanPath(normalized);
    } else {
        normalized = QDir::cleanPath(normalized);
    }

    if (m_path == normalized)
        return;

    const bool enteringRecent = (normalized == QLatin1String("recent:///"));
    m_path = normalized;
    m_selectedPaths.clear();
    m_pendingDeletedPaths.clear();
    m_anchorIndex = -1;
    m_trashTotalSize = 0;
    m_dirSizeCache.clear();
    m_dirItemCountCache.clear();
    m_expandedPaths.clear();
    m_treeChildren.clear();
    m_treeLoadingPaths.clear();
    ++m_treeGen;
    if (m_dirSizeCancel)
        m_dirSizeCancel->store(true);
    ++m_dirSizeGen;
    if (m_archiveNeedsPassword) {
        m_archiveNeedsPassword = false;
        emit archiveNeedsPasswordChanged();
    }
    if (enteringRecent) {
        if (m_sortField != SortField::Modified) {
            m_sortField = SortField::Modified;
            emit sortFieldChanged();
        }
        if (m_sortOrder != SortOrder::Descending) {
            m_sortOrder = SortOrder::Descending;
            emit sortOrderChanged();
        }
    }
    if (!qFuzzyIsNull(m_savedScrollY)) {
        m_savedScrollY = 0.0;
        emit savedScrollYChanged();
    }
    m_loadInFlight = true;
    if (m_hasLoadedOnce) {
        m_hasLoadedOnce = false;
        emit hasLoadedOnceChanged();
    }
    if (!m_allEntries.isEmpty() || !m_visible.isEmpty()) {
        beginResetModel();
        m_allEntries.clear();
        m_visible.clear();
        endResetModel();
        emit countChanged();
    }
    emit pathChanged();
    emit selectionChanged();
    updateWatcher();
    startLoad(true);
}

void FileModel::setShowHidden(bool showHidden) {
    if (m_showHidden == showHidden)
        return;
    m_showHidden = showHidden;
    m_dirItemCountCache.clear();
    emit showHiddenChanged();
    applyFilterAndSort();
    if (!m_visible.isEmpty()) {
        emit dataChanged(index(0, 0), index(static_cast<int>(m_visible.size()) - 1, 0), { HasChildrenRole });
    }
    scheduleDirSizesIfNeeded();
}

void FileModel::setFoldersFirst(bool foldersFirst) {
    if (m_foldersFirst == foldersFirst)
        return;
    m_foldersFirst = foldersFirst;
    emit foldersFirstChanged();
    applyFilterAndSort();
}

void FileModel::setSortField(SortField field) {
    if (m_sortField == field)
        return;
    m_sortField = field;
    emit sortFieldChanged();
    applyFilterAndSort();
}

void FileModel::setSortOrder(SortOrder order) {
    if (m_sortOrder == order)
        return;
    m_sortOrder = order;
    emit sortOrderChanged();
    applyFilterAndSort();
}

void FileModel::setFilterQuery(const QString& query) {
    if (m_filterQuery == query)
        return;
    const bool wasRecursive = m_recursiveSearch && !m_filterQuery.trimmed().isEmpty();
    m_filterQuery = query;
    emit filterQueryChanged();
    if (!qFuzzyIsNull(m_savedScrollY)) {
        m_savedScrollY = 0.0;
        emit savedScrollYChanged();
    }
    applyFilterAndSort();
    const bool nowRecursive = m_recursiveSearch && !m_filterQuery.trimmed().isEmpty();
    if (nowRecursive || wasRecursive)
        startLoad();
}

void FileModel::setRecursiveSearch(bool recursive) {
    if (m_recursiveSearch == recursive)
        return;
    m_recursiveSearch = recursive;
    emit recursiveSearchChanged();
    if (!m_filterQuery.trimmed().isEmpty())
        startLoad();
}

void FileModel::refresh() {
    m_incrementalReload = m_hasLoadedOnce && !m_visible.isEmpty();
    startLoad();
    if (m_treeEnabled && !m_expandedPaths.isEmpty()) {
        const QStringList exp = m_expandedPaths.values();
        for (const QString& p : exp)
            loadTreeChildren(p);
    }
}

void FileModel::updateWatcher() {
    const QStringList existingDirs = m_watcher.directories();
    if (!existingDirs.isEmpty())
        m_watcher.removePaths(existingDirs);
    const QStringList existingFiles = m_watcher.files();
    if (!existingFiles.isEmpty())
        m_watcher.removePaths(existingFiles);

    if (isTrash()) {
        const QString p = TrashHelper::filesDir(m_trashRootOverride);
        if (!p.isEmpty() && QFileInfo::exists(p))
            m_watcher.addPath(p);
    } else if (isRecent()) {
        const QString xbelPath = m_recentXbelOverride.isEmpty()
                                     ? (QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                                        QStringLiteral("/recently-used.xbel"))
                                     : m_recentXbelOverride;
        if (!xbelPath.isEmpty() && QFileInfo::exists(xbelPath))
            m_watcher.addPath(xbelPath);
    } else if (ArchiveHelper::isArchiveUri(m_path)) {
        const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(m_path);
        if (parts.valid && QFileInfo::exists(parts.archivePath))
            m_watcher.addPath(parts.archivePath);
    } else if (!m_path.isEmpty() && QFileInfo::exists(m_path)) {
        m_watcher.addPath(m_path);
    }
}

void FileModel::startLoad(bool clearImmediately) {
    if (m_path.isEmpty())
        return;

    if (m_cancelFlag)
        m_cancelFlag->store(true);
    m_cancelFlag = std::make_shared<std::atomic_bool>(false);
    const auto cancelFlag = m_cancelFlag;
    const quint64 gen = ++m_generation;
    m_loadInFlight = true;
    if (clearImmediately) {
        m_incrementalReload = false;
        m_reloadPending = false;
        m_dirSizeCache.clear();
        m_dirItemCountCache.clear();
        m_expandedPaths.clear();
        m_treeChildren.clear();
        m_treeLoadingPaths.clear();
        ++m_treeGen;
        if (m_dirSizeCancel)
            m_dirSizeCancel->store(true);
        ++m_dirSizeGen;
    }

    m_pendingLoadingFlag = true;
    if (clearImmediately) {
        m_loadingDelay.stop();
        if (!m_loading) {
            m_loading = true;
            emit loadingChanged();
        }
    } else {
        m_loadingDelay.start();
    }

    if (!m_errorString.isEmpty()) {
        m_errorString.clear();
        emit errorStringChanged();
    }

    const QString targetPath = m_path;
    const QString trashOverride = m_trashRootOverride;
    const QString xbelOverride = m_recentXbelOverride;
    const bool isVfs = targetPath.contains(QStringLiteral("://")) &&
                       targetPath != QLatin1String("trash:///") &&
                       targetPath != QLatin1String("recent:///") &&
                       !ArchiveHelper::isArchiveUri(targetPath) &&
                       PluginManager::instance()->handlesVfsScheme(QUrl(targetPath).scheme());
    const bool isVirt = (targetPath == QLatin1String("trash:///") || targetPath == QLatin1String("recent:///") ||
                         ArchiveHelper::isArchiveUri(targetPath) || isVfs);
    const bool doRecursive = m_recursiveSearch && !m_filterQuery.trimmed().isEmpty() && !isVirt;
    const QString query = m_filterQuery.trimmed();
    const bool probeChildren = m_treeEnabled;

    QThreadPool::globalInstance()->start([this, targetPath, trashOverride, xbelOverride, doRecursive, query, isVfs, probeChildren, cancelFlag, gen]() {
        QMimeDatabase mimeDb;
        const QHash<QString, QString> stdPlaceIcons = buildStdPlaceIcons();
        QList<FileEntry> entries;
        QString err;
        bool arcNeedsPassword = false;
        qint64 trashBytes = 0;

        if (targetPath == QLatin1String("trash:///")) {
            const QList<TrashEntry> trashed = TrashHelper::listTrash(trashOverride);
            entries.reserve(trashed.size());
            for (const TrashEntry& te : trashed) {
                if (cancelFlag->load())
                    return;
                const QFileInfo fi(te.trashFilePath);
                entries.append(buildEntry(fi, mimeDb, stdPlaceIcons, false, true, te.originalPath, te.trashName, te.deletionDate));
            }
            trashBytes = TrashHelper::totalSize(trashOverride);
        } else if (targetPath == QLatin1String("recent:///")) {
            entries = loadRecentEntries(xbelOverride, mimeDb, *cancelFlag);
        } else if (ArchiveHelper::isArchiveUri(targetPath)) {
            const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(targetPath);
            if (!parts.valid) {
                err = QStringLiteral("Invalid archive URI");
            } else {
                QList<ArchiveItemEntry> arcEntries;
                const QString pw = ArchiveHelper::archivePassword(parts.archivePath);
                ArchiveHelper::listDirectory(parts.archivePath, parts.innerPath, pw, &arcEntries, &arcNeedsPassword,
                    &err, cancelFlag.get());
                entries.reserve(arcEntries.size());
                for (const ArchiveItemEntry& ae : arcEntries) {
                    if (cancelFlag->load())
                        return;
                    entries.append(buildArchiveFileEntry(ae, mimeDb));
                }
            }
        } else if (isVfs) {
            const QVariantList vfsList = PluginManager::instance()->listVirtualDirectory(targetPath, &err);
            entries.reserve(vfsList.size());
            for (const QVariant& vv : vfsList) {
                if (cancelFlag->load())
                    return;
                const QVariantMap vm = vv.toMap();
                FileEntry e;
                e.name = vm.value(QStringLiteral("name")).toString();
                e.path = vm.value(QStringLiteral("path")).toString();
                e.isDir = vm.value(QStringLiteral("isDir"), false).toBool();
                e.size = vm.value(QStringLiteral("size"), 0).toLongLong();
                e.formattedSize = e.isDir ? QString() : formatBytes(e.size);
                e.modified = vm.value(QStringLiteral("modified")).toDateTime();
                e.formattedDate = e.modified.isValid() ? formatDateTime(e.modified) : QString();
                e.mimeType = vm.value(QStringLiteral("mimeType"),
                    e.isDir ? QStringLiteral("inode/directory") : QStringLiteral("application/octet-stream")).toString();
                e.mimeDescription = vm.value(QStringLiteral("mimeDescription"), e.mimeType).toString();
                e.iconName = vm.value(QStringLiteral("iconName"),
                    e.isDir ? QStringLiteral("folder") : QStringLiteral("text-x-generic")).toString();
                e.suffix = e.isDir ? QString() : QFileInfo(e.name).suffix();
                e.isHidden = e.name.startsWith(QLatin1Char('.'));
                e.isThumbnailable = vm.value(QStringLiteral("isThumbnailable"), false).toBool();
                entries.append(std::move(e));
            }
        } else {
            const QFileInfo dirInfo(targetPath);
            if (!dirInfo.exists()) {
                err = QStringLiteral("Directory does not exist: %1").arg(targetPath);
            } else if (!dirInfo.isDir()) {
                err = QStringLiteral("Not a directory: %1").arg(targetPath);
            } else if (!dirInfo.isReadable()) {
                err = QStringLiteral("Permission denied: %1").arg(targetPath);
            } else if (doRecursive) {
                QDirIterator it(targetPath, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
                int count = 0;
                constexpr int kMaxRecursiveResults = 3000;
                while (it.hasNext()) {
                    if (cancelFlag->load())
                        return;
                    it.next();
                    const QFileInfo fi = it.fileInfo();
                    if (fi.fileName().contains(query, Qt::CaseInsensitive)) {
                        entries.append(buildEntry(fi, mimeDb, stdPlaceIcons, false));
                        if (++count >= kMaxRecursiveResults)
                            break;
                    }
                }
            } else {
                QDirIterator dirIt(targetPath, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
                while (dirIt.hasNext()) {
                    if (cancelFlag->load())
                        return;
                    dirIt.next();
                    entries.append(buildEntry(dirIt.fileInfo(), mimeDb, stdPlaceIcons, probeChildren));
                }
            }
        }

        if (cancelFlag->load())
            return;

        QMetaObject::invokeMethod(
            this,
            [this, gen, entries = std::move(entries), err, arcNeedsPassword, trashBytes, probeChildren]() mutable {
                if (gen != m_generation)
                    return;

                m_loadInFlight = false;
                m_probedTreeChildren = probeChildren;
                m_trashTotalSize = trashBytes;
                m_pendingLoadingFlag = false;
                m_loadingDelay.stop();
                if (m_loading) {
                    m_loading = false;
                    emit loadingChanged();
                }

                if (arcNeedsPassword) {
                    const ArchiveUriParts arcParts = ArchiveHelper::parseArchiveUri(m_path);
                    if (arcParts.valid)
                        ArchiveHelper::clearArchivePassword(arcParts.archivePath);
                }
                if (m_archiveNeedsPassword != arcNeedsPassword) {
                    m_archiveNeedsPassword = arcNeedsPassword;
                    emit archiveNeedsPasswordChanged();
                }

                if (m_errorString != err) {
                    m_errorString = err;
                    emit errorStringChanged();
                }

                m_allEntries = std::move(entries);
                if (!m_hasLoadedOnce) {
                    m_hasLoadedOnce = true;
                    emit hasLoadedOnceChanged();
                }
                applyFilterAndSort(m_incrementalReload);
                m_incrementalReload = false;
                if (m_reloadPending) {
                    m_reloadPending = false;
                    m_watchDebounce.start();
                }
            },
            Qt::QueuedConnection);
    });
}

QList<FileEntry> FileModel::buildFilteredSortedLevel(const QList<FileEntry>& src, int depth) const {
    const QString query = m_filterQuery.trimmed();

    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);

    const bool asc = (m_sortOrder == SortOrder::Ascending);
    const bool foldersFirst = m_foldersFirst;
    const SortField field = m_sortField;

    QList<FileEntry> out;
    out.reserve(src.size());
    for (FileEntry e : src) {
        if (m_pendingDeletedPaths.contains(e.path))
            continue;
        if (!m_showHidden && e.isHidden)
            continue;
        if (!query.isEmpty() && !e.name.contains(query, Qt::CaseInsensitive))
            continue;
        if (!m_filterExtensions.isEmpty() && !entryMatchesFilterExtensions(e, m_filterExtensions))
            continue;
        e.treeDepth = depth;
        out.append(std::move(e));
    }
    std::sort(out.begin(), out.end(), [&](const FileEntry& a, const FileEntry& b) {
        if (foldersFirst && a.isDir != b.isDir)
            return a.isDir;

        int cmp = 0;
        switch (field) {
        case SortField::Name:
            cmp = collator.compare(a.name, b.name);
            break;
        case SortField::Size:
            if (a.size != b.size)
                cmp = (a.size < b.size) ? -1 : 1;
            else
                cmp = collator.compare(a.name, b.name);
            break;
        case SortField::Modified:
            if (a.modified != b.modified)
                cmp = (a.modified < b.modified) ? -1 : 1;
            else
                cmp = collator.compare(a.name, b.name);
            break;
        case SortField::Type:
            cmp = collator.compare(a.mimeDescription, b.mimeDescription);
            if (cmp == 0)
                cmp = collator.compare(a.name, b.name);
            break;
        }
        return asc ? (cmp < 0) : (cmp > 0);
    });
    return out;
}

void FileModel::applyFilterAndSort(bool allowIncremental) {
    const QString query = m_filterQuery.trimmed();

    QList<FileEntry> topFiltered = buildFilteredSortedLevel(m_allEntries, 0);
    QList<FileEntry> filtered;

    const bool canExpandTree = m_treeEnabled && query.isEmpty() && m_filterExtensions.isEmpty()
        && !isTrash() && !isRecent() && !isArchive() && !m_expandedPaths.isEmpty();

    if (!canExpandTree) {
        filtered = std::move(topFiltered);
    } else {
        filtered.reserve(topFiltered.size() + 64);
        QSet<QString> visited;
        auto appendTree = [&](auto& self, const QList<FileEntry>& list, int depth) -> void {
            for (const FileEntry& e : list) {
                filtered.append(e);
                if (e.isDir && depth < 12 && m_expandedPaths.contains(e.path) && !visited.contains(e.path)) {
                    auto it = m_treeChildren.constFind(e.path);
                    if (it != m_treeChildren.constEnd()) {
                        visited.insert(e.path);
                        QList<FileEntry> kids = buildFilteredSortedLevel(it.value(), depth + 1);
                        self(self, kids, depth + 1);
                    }
                }
            }
        };
        appendTree(appendTree, topFiltered, 0);
    }

    if (allowIncremental && !m_visible.isEmpty() && !filtered.isEmpty()) {
        QHash<QString, int> newIndexByPath;
        newIndexByPath.reserve(filtered.size());
        for (int i = 0; i < filtered.size(); ++i)
            newIndexByPath.insert(filtered.at(i).path, i);

        // Estimate moves needed for surviving items to keep huge re-sorts fast
        int survivingCount = 0;
        int outOfOrder = 0;
        int lastNewIdx = -1;
        for (const FileEntry& oldEntry : std::as_const(m_visible)) {
            auto it = newIndexByPath.constFind(oldEntry.path);
            if (it != newIndexByPath.constEnd()) {
                ++survivingCount;
                if (it.value() < lastNewIdx)
                    ++outOfOrder;
                lastNewIdx = it.value();
            }
        }

        if (survivingCount > 0 && outOfOrder <= 40) {
            const int oldCount = static_cast<int>(m_visible.size());

            // 1. Remove entries no longer present (reverse contiguous ranges)
            for (int i = static_cast<int>(m_visible.size()) - 1; i >= 0; --i) {
                if (newIndexByPath.contains(m_visible.at(i).path))
                    continue;
                int start = i;
                while (start > 0 && !newIndexByPath.contains(m_visible.at(start - 1).path))
                    --start;
                beginRemoveRows(QModelIndex(), start, i);
                m_visible.remove(start, i - start + 1);
                endRemoveRows();
                i = start;
            }

            // 2. Reorder surviving entries into target relative order (upward moves only)
            QStringList survivingOrder;
            survivingOrder.reserve(survivingCount);
            for (const FileEntry& ne : filtered) {
                for (const FileEntry& oe : std::as_const(m_visible)) {
                    if (oe.path == ne.path) {
                        survivingOrder.append(ne.path);
                        break;
                    }
                }
            }
            for (int i = 0; i < survivingOrder.size(); ++i) {
                if (m_visible.at(i).path == survivingOrder.at(i))
                    continue;
                int fromIdx = -1;
                for (int k = i + 1; k < m_visible.size(); ++k) {
                    if (m_visible.at(k).path == survivingOrder.at(i)) {
                        fromIdx = k;
                        break;
                    }
                }
                if (fromIdx > i) {
                    beginMoveRows(QModelIndex(), fromIdx, fromIdx, QModelIndex(), i);
                    m_visible.move(fromIdx, i);
                    endMoveRows();
                }
            }

            // 3. Insert newly added entries (forward contiguous ranges)
            int pos = 0;
            while (pos < filtered.size()) {
                if (pos < m_visible.size() && m_visible.at(pos).path == filtered.at(pos).path) {
                    ++pos;
                    continue;
                }
                int endPos = pos + 1;
                if (pos < m_visible.size()) {
                    const QString& anchorPath = m_visible.at(pos).path;
                    while (endPos < filtered.size() && filtered.at(endPos).path != anchorPath)
                        ++endPos;
                } else {
                    endPos = static_cast<int>(filtered.size());
                }
                beginInsertRows(QModelIndex(), pos, endPos - 1);
                for (int j = pos; j < endPos; ++j)
                    m_visible.insert(j, filtered.at(j));
                endInsertRows();
                pos = endPos;
            }

            // 4. Update metadata on changed rows
            int firstChanged = -1;
            int lastChanged = -1;
            for (int i = 0; i < filtered.size(); ++i) {
                if (!fileEntriesEqual(m_visible.at(i), filtered.at(i))) {
                    m_visible[i] = std::move(filtered[i]);
                    if (firstChanged < 0)
                        firstChanged = i;
                    lastChanged = i;
                }
            }
            if (firstChanged >= 0)
                emit dataChanged(index(firstChanged, 0), index(lastChanged, 0));

            const bool hadPendingSel = !m_pendingSelectPaths.isEmpty();
            if (hadPendingSel) {
                m_selectedPaths.clear();
                for (const QString& p : std::as_const(m_pendingSelectPaths))
                    m_selectedPaths.insert(p);
                m_pendingSelectPaths.clear();
                pruneSelectionToVisible();
                emitSelectedDataChanged();
                notifySelectionChanged();
            } else {
                const int beforeSel = m_selectedPaths.size();
                pruneSelectionToVisible();
                if (m_selectedPaths.size() != beforeSel || firstChanged >= 0 || static_cast<int>(m_visible.size()) != oldCount)
                    notifySelectionChanged();
            }

            if (static_cast<int>(m_visible.size()) != oldCount)
                emit countChanged();
            if (!m_pendingScrollPath.isEmpty())
                emit pendingScrollPathChanged();
            updatePartialDownloadTimer();
            return;
        }
    } else if (allowIncremental && !m_visible.isEmpty() && filtered.isEmpty()) {
        beginRemoveRows(QModelIndex(), 0, static_cast<int>(m_visible.size()) - 1);
        m_visible.clear();
        endRemoveRows();
        m_pendingSelectPaths.clear();
        pruneSelectionToVisible();
        emit countChanged();
        notifySelectionChanged();
        updatePartialDownloadTimer();
        return;
    }

    beginResetModel();
    m_visible = std::move(filtered);
    if (!m_pendingSelectPaths.isEmpty()) {
        m_selectedPaths.clear();
        for (const QString& p : std::as_const(m_pendingSelectPaths))
            m_selectedPaths.insert(p);
        m_pendingSelectPaths.clear();
    }
    pruneSelectionToVisible();
    endResetModel();

    emit countChanged();
    notifySelectionChanged();
    updatePartialDownloadTimer();
    emit modelResetCompleted();
}

void FileModel::pruneSelectionToVisible() {
    if (m_selectedPaths.isEmpty()) {
        m_anchorIndex = -1;
        return;
    }

    QSet<QString> visiblePaths;
    visiblePaths.reserve(m_visible.size());
    for (const FileEntry& e : std::as_const(m_visible))
        visiblePaths.insert(e.path);

    for (auto it = m_selectedPaths.begin(); it != m_selectedPaths.end();) {
        if (!visiblePaths.contains(*it))
            it = m_selectedPaths.erase(it);
        else
            ++it;
    }

    if (m_anchorIndex >= m_visible.size())
        m_anchorIndex = m_visible.isEmpty() ? -1 : 0;
}

void FileModel::emitSelectedDataChanged() {
    if (!m_visible.isEmpty())
        emit dataChanged(index(0, 0), index(static_cast<int>(m_visible.size()) - 1, 0), { SelectedRole, SelectedPrevRole, SelectedNextRole });
    notifySelectionChanged();
}

void FileModel::selectOnly(int index) {
    if (index < 0 || index >= m_visible.size()) {
        clearSelection();
        return;
    }
    m_selectedPaths.clear();
    m_selectedPaths.insert(m_visible.at(index).path);
    m_anchorIndex = index;
    emitSelectedDataChanged();
}

void FileModel::toggleSelect(int index) {
    if (index < 0 || index >= m_visible.size())
        return;
    const QString& p = m_visible.at(index).path;
    if (m_selectedPaths.contains(p))
        m_selectedPaths.remove(p);
    else
        m_selectedPaths.insert(p);
    m_anchorIndex = index;
    const QModelIndex mi = this->index(index, 0);
    emit dataChanged(mi, mi, { SelectedRole });
    notifySelectionChanged();
}

void FileModel::selectRange(int fromIndex, int toIndex) {
    if (m_visible.isEmpty())
        return;
    const int start = std::clamp(std::min(fromIndex, toIndex), 0, static_cast<int>(m_visible.size()) - 1);
    const int end = std::clamp(std::max(fromIndex, toIndex), 0, static_cast<int>(m_visible.size()) - 1);
    m_selectedPaths.clear();
    for (int i = start; i <= end; ++i)
        m_selectedPaths.insert(m_visible.at(i).path);
    if (m_anchorIndex < 0)
        m_anchorIndex = start;
    emitSelectedDataChanged();
}

void FileModel::selectItem(int index, bool ctrl, bool shift) {
    if (index < 0 || index >= m_visible.size())
        return;
    if (shift && m_anchorIndex >= 0 && m_anchorIndex < m_visible.size()) {
        selectRange(m_anchorIndex, index);
    } else if (ctrl) {
        toggleSelect(index);
    } else {
        selectOnly(index);
    }
}

void FileModel::selectIndices(const QList<int>& indices, bool additive) {
    if (!additive)
        m_selectedPaths.clear();
    for (int idx : indices) {
        if (idx >= 0 && idx < m_visible.size())
            m_selectedPaths.insert(m_visible.at(idx).path);
    }
    if (!indices.isEmpty())
        m_anchorIndex = indices.last();
    emitSelectedDataChanged();
}

void FileModel::selectAll() {
    m_selectedPaths.clear();
    for (const FileEntry& e : std::as_const(m_visible))
        m_selectedPaths.insert(e.path);
    if (!m_visible.isEmpty() && m_anchorIndex < 0)
        m_anchorIndex = 0;
    emitSelectedDataChanged();
}

void FileModel::clearSelection() {
    if (m_selectedPaths.isEmpty() && m_anchorIndex == -1)
        return;
    m_selectedPaths.clear();
    m_anchorIndex = -1;
    emitSelectedDataChanged();
}

bool FileModel::isSelected(int index) const {
    if (index < 0 || index >= m_visible.size())
        return false;
    return m_selectedPaths.contains(m_visible.at(index).path);
}

QStringList FileModel::selectedPaths() const {
    QStringList out;
    out.reserve(m_selectedPaths.size());
    for (const FileEntry& e : std::as_const(m_visible)) {
        if (m_selectedPaths.contains(e.path))
            out.append(e.path);
    }
    return out;
}

QStringList FileModel::selectedTrashNames() const {
    QStringList out;
    for (const FileEntry& e : std::as_const(m_visible)) {
        if (m_selectedPaths.contains(e.path) && !e.trashName.isEmpty())
            out.append(e.trashName);
    }
    return out;
}

int FileModel::indexOfPath(const QString& path) const {
    const bool isSpecial = path.startsWith(QLatin1String("archive://")) ||
                           path.startsWith(QLatin1String("trash://")) ||
                           path.startsWith(QLatin1String("recent://"));
    const QString clean = isSpecial ? path : QDir::cleanPath(path);
    for (int i = 0; i < m_visible.size(); ++i) {
        if (m_visible.at(i).path == clean || m_visible.at(i).path == path)
            return i;
    }
    return -1;
}

QVariantMap FileModel::get(int index) const {
    if (index < 0 || index >= m_visible.size())
        return {};
    const FileEntry& e = m_visible.at(index);
    const QString stem = stripExtension(e.name, e.isDir);
    const QString ext = (m_showFileExtensions && !e.isDir && stem.size() < e.name.size())
        ? e.name.mid(stem.size()) : QString();
    return {
        { QStringLiteral("name"), e.name },
        { QStringLiteral("displayName"), m_showFileExtensions ? e.name : stem },
        { QStringLiteral("baseName"), stem },
        { QStringLiteral("extension"), ext },
        { QStringLiteral("path"), e.path },
        { QStringLiteral("suffix"), e.suffix },
        { QStringLiteral("size"), e.size },
        { QStringLiteral("formattedSize"), e.formattedSize },
        { QStringLiteral("modified"), e.modified },
        { QStringLiteral("formattedDate"), e.formattedDate },
        { QStringLiteral("isDir"), e.isDir },
        { QStringLiteral("isSymlink"), e.isSymlink },
        { QStringLiteral("symlinkTarget"), e.symlinkTarget },
        { QStringLiteral("isHidden"), e.isHidden },
        { QStringLiteral("isExecutable"), e.isExecutable },
        { QStringLiteral("isEncrypted"), e.isEncrypted },
        { QStringLiteral("mimeType"), e.mimeType },
        { QStringLiteral("mimeDescription"), e.mimeDescription },
        { QStringLiteral("iconName"), e.iconName },
        { QStringLiteral("isThumbnailable"), e.isThumbnailable },
        { QStringLiteral("isPartialDownload"), e.isPartialDownload },
        { QStringLiteral("isDownloadingActively"), e.isDownloadingActively },
        { QStringLiteral("selected"), m_selectedPaths.contains(e.path) },
        { QStringLiteral("originalPath"), e.originalPath },
        { QStringLiteral("trashName"), e.trashName },
        { QStringLiteral("treeDepth"), e.treeDepth },
        { QStringLiteral("isExpanded"), e.isDir && m_expandedPaths.contains(e.path) },
        { QStringLiteral("hasChildren"), e.isDir && !isTrash() && !isRecent() && !isArchive() &&
                                             (m_expandedPaths.contains(e.path) ||
                                              (m_showHidden ? (e.childFlags != 0) : ((e.childFlags & 0x01) != 0))) },
        { QStringLiteral("isGroupFirst"), data(this->index(index, 0), GroupFirstRole).toBool() },
        { QStringLiteral("isGroupLast"), data(this->index(index, 0), GroupLastRole).toBool() },
    };
}

void FileModel::selectPathsWhenLoaded(const QStringList& paths) {
    m_pendingSelectPaths = paths;
}

void FileModel::setSavedScrollY(qreal y) {
    const qreal clamped = std::max<qreal>(0.0, y);
    if (qFuzzyCompare(m_savedScrollY + 1.0, clamped + 1.0))
        return;
    m_savedScrollY = clamped;
    emit savedScrollYChanged();
}

void FileModel::setPendingScrollPath(const QString& path) {
    const bool isSpecial = path.startsWith(QLatin1String("archive://")) ||
                           path.startsWith(QLatin1String("trash://")) ||
                           path.startsWith(QLatin1String("recent://"));
    const QString clean = path.isEmpty() ? QString() : (isSpecial ? path : QDir::cleanPath(path));
    if (m_pendingScrollPath == clean)
        return;
    m_pendingScrollPath = clean;
    emit pendingScrollPathChanged();
}

void FileModel::clearPendingScrollPath() {
    if (m_pendingScrollPath.isEmpty())
        return;
    m_pendingScrollPath.clear();
    emit pendingScrollPathChanged();
}

QString FileModel::formattedTrashSize() const {
    return formatBytes(std::max<qint64>(0, m_trashTotalSize));
}

void FileModel::notifySelectionChanged() {
    emit selectionChanged();
    scheduleDirSizesIfNeeded();
}

void FileModel::scheduleDirSizesIfNeeded() {
    if (m_selectedPaths.isEmpty() || isArchive() || isRecent())
        return;

    QStringList missingDirs;
    for (const FileEntry& e : std::as_const(m_visible)) {
        if (e.isDir && m_selectedPaths.contains(e.path) &&
            (!m_dirSizeCache.contains(e.path) || !m_dirItemCountCache.contains(e.path))) {
            missingDirs.append(e.path);
        }
    }
    if (missingDirs.isEmpty())
        return;

    if (m_dirSizeCancel)
        m_dirSizeCancel->store(true);
    m_dirSizeCancel = std::make_shared<std::atomic_bool>(false);
    const auto cancelFlag = m_dirSizeCancel;
    const quint64 gen = ++m_dirSizeGen;
    const bool includeHidden = m_showHidden;
    QPointer<FileModel> self(this);

    QThreadPool::globalInstance()->start([self, missingDirs, cancelFlag, gen, includeHidden]() {
        struct DirStats {
            qint64 bytes = 0;
            int directCount = 0;
        };
        QHash<QString, DirStats> computed;
        for (const QString& dirPath : missingDirs) {
            if (cancelFlag->load())
                return;
            const QString cleanDir = QDir::cleanPath(dirPath);
            if (cleanDir == QLatin1String("/proc") || cleanDir.startsWith(QLatin1String("/proc/")) ||
                cleanDir == QLatin1String("/sys") || cleanDir.startsWith(QLatin1String("/sys/")) ||
                cleanDir == QLatin1String("/dev") || cleanDir.startsWith(QLatin1String("/dev/"))) {
                continue;
            }
            DirStats st;
            const QDir::Filters directFilter = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System |
                                               (includeHidden ? QDir::Hidden : QDir::Filters());
            QDirIterator directIt(cleanDir, directFilter);
            while (directIt.hasNext()) {
                if (cancelFlag->load())
                    return;
                directIt.next();
                ++st.directCount;
            }
            qint64 seenSub = 0;
            QDirIterator it(cleanDir, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                QDirIterator::Subdirectories);
            while (it.hasNext()) {
                if (cancelFlag->load())
                    return;
                it.next();
                const QFileInfo fi = it.fileInfo();
                if (!fi.isSymLink())
                    st.bytes += std::max<qint64>(0, fi.size());
                if (++seenSub >= 250000)
                    break;
            }
            computed.insert(dirPath, st);
        }
        if (cancelFlag->load() || !self)
            return;
        QMetaObject::invokeMethod(self, [self, gen, computed = std::move(computed)]() {
            if (!self || gen != self->m_dirSizeGen)
                return;
            if (self->m_dirSizeCache.size() > 512)
                self->m_dirSizeCache.clear();
            if (self->m_dirItemCountCache.size() > 512)
                self->m_dirItemCountCache.clear();
            for (auto it = computed.constBegin(); it != computed.constEnd(); ++it) {
                self->m_dirSizeCache.insert(it.key(), it.value().bytes);
                self->m_dirItemCountCache.insert(it.key(), it.value().directCount);
            }
            emit self->selectionChanged();
        }, Qt::QueuedConnection);
    });
}

qint64 FileModel::selectedTotalSize() const {
    qint64 total = 0;
    for (const FileEntry& e : std::as_const(m_visible)) {
        if (!m_selectedPaths.contains(e.path))
            continue;
        if (e.isDir)
            total += m_dirSizeCache.value(e.path, 0);
        else
            total += e.size;
    }
    return total;
}

QString FileModel::selectionSummary() const {
    if (m_loading || m_loadInFlight || !m_hasLoadedOnce)
        return m_cachedSelectionSummary;

    const auto* t = I18n::instance();
    if (!m_selectedPaths.isEmpty()) {
        int fileCount = 0;
        int dirCount = 0;
        int sizedDirCount = 0;
        qint64 totalBytes = 0;
        for (const FileEntry& e : std::as_const(m_visible)) {
            if (!m_selectedPaths.contains(e.path))
                continue;
            if (e.isDir) {
                ++dirCount;
                if (m_dirSizeCache.contains(e.path)) {
                    ++sizedDirCount;
                    totalBytes += m_dirSizeCache.value(e.path);
                }
            } else {
                ++fileCount;
                totalBytes += e.size;
            }
        }
        const int sel = fileCount + dirCount;
        if (sel == 1) {
            for (const FileEntry& e : std::as_const(m_visible)) {
                if (m_selectedPaths.contains(e.path)) {
                    const QString shown = m_showFileExtensions ? e.name : stripExtension(e.name, e.isDir);
                    QString out;
                    if (!e.isDir)
                        out = QStringLiteral("«%1» · %2").arg(shown, e.formattedSize);
                    else {
                        const bool hasCount = m_dirItemCountCache.contains(e.path);
                        const bool hasSize = m_dirSizeCache.contains(e.path);
                        if (hasCount && hasSize) {
                            out = QStringLiteral("«%1» · %2 · %3")
                                .arg(shown, t->pluralItems(m_dirItemCountCache.value(e.path)),
                                    formatBytes(m_dirSizeCache.value(e.path)));
                        } else if (hasCount) {
                            out = QStringLiteral("«%1» · %2").arg(shown, t->pluralItems(m_dirItemCountCache.value(e.path)));
                        } else if (hasSize) {
                            out = QStringLiteral("«%1» · %2").arg(shown, formatBytes(m_dirSizeCache.value(e.path)));
                        } else {
                            out = QStringLiteral("«%1»").arg(shown);
                        }
                    }
                    m_cachedSelectionSummary = out;
                    return out;
                }
            }
        }
        const QString out = (fileCount > 0 || sizedDirCount > 0)
            ? t->selectedSummary(sel, formatBytes(totalBytes))
            : t->selectedSummary(sel, QString());
        m_cachedSelectionSummary = out;
        return out;
    }

    const int n = static_cast<int>(m_visible.size());
    QString out;
    if (n == 0) {
        if (isTrash())
            out = t->tr(QStringLiteral("empty_trash_state"));
        else if (isRecent())
            out = t->tr(QStringLiteral("empty_recent"));
        else
            out = t->tr(QStringLiteral("empty_folder"));
    } else {
        out = t->pluralItems(n);
    }
    m_cachedSelectionSummary = out;
    return out;
}

void FileModel::updatePartialDownloadTimer() {
    const QStringList watched = m_partialWatcher.files();
    if (!watched.isEmpty())
        m_partialWatcher.removePaths(watched);

    if (isTrash() || isArchive()) {
        m_partialPollTimer.stop();
        m_partialLastSizes.clear();
        m_partialLastGrowthMs.clear();
        return;
    }

    QSet<QString> activePaths;
    bool anyActive = false;
    for (const FileEntry& e : std::as_const(m_visible)) {
        if (!e.isPartialDownload)
            continue;
        if (e.isDownloadingActively) {
            anyActive = true;
            activePaths.insert(e.path);
        } else {
            m_partialLastSizes.remove(e.path);
            m_partialLastGrowthMs.remove(e.path);
            if (QFileInfo::exists(e.path))
                m_partialWatcher.addPath(e.path);
        }
    }

    // Drop tracking state for files that disappeared or finished downloading
    for (auto it = m_partialLastSizes.begin(); it != m_partialLastSizes.end();) {
        if (!activePaths.contains(it.key()))
            it = m_partialLastSizes.erase(it);
        else
            ++it;
    }
    for (auto it = m_partialLastGrowthMs.begin(); it != m_partialLastGrowthMs.end();) {
        if (!activePaths.contains(it.key()))
            it = m_partialLastGrowthMs.erase(it);
        else
            ++it;
    }

    if (anyActive) {
        if (!m_partialPollTimer.isActive())
            m_partialPollTimer.start();
    } else {
        m_partialPollTimer.stop();
        m_partialLastSizes.clear();
        m_partialLastGrowthMs.clear();
    }
}

void FileModel::onPartialFileChanged(const QString& path) {
    if (isTrash() || isArchive())
        return;
    if (m_partialWatcher.files().contains(path))
        m_partialWatcher.removePath(path);

    for (int i = 0; i < m_visible.size(); ++i) {
        FileEntry& e = m_visible[i];
        if (!e.isPartialDownload || e.path != path)
            continue;
        QFileInfo fi(path);
        fi.refresh();
        if (!fi.exists())
            return;

        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        const qint64 newSize = fi.size();
        const QDateTime newMod = fi.lastModified();
        QList<int> roles;
        if (newSize != e.size) {
            e.size = newSize;
            e.formattedSize = formatBytes(newSize);
            roles << SizeRole << FormattedSizeRole;
        }
        if (newMod.isValid() && newMod != e.modified) {
            e.modified = newMod;
            e.formattedDate = formatDateTime(newMod);
            roles << ModifiedRole << FormattedDateRole;
        }
        if (!e.isDownloadingActively) {
            e.isDownloadingActively = true;
            roles << IsDownloadingActivelyRole;
        }
        e.lastGrowthMs = nowMs;
        m_partialLastSizes.insert(path, newSize);
        m_partialLastGrowthMs.insert(path, nowMs);
        if (!roles.isEmpty()) {
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx, roles);
        }
        if (!m_partialPollTimer.isActive())
            m_partialPollTimer.start();
        return;
    }
}

void FileModel::pollPartialDownloads() {
    if (m_visible.isEmpty() || isTrash() || isArchive()) {
        m_partialPollTimer.stop();
        m_partialLastSizes.clear();
        m_partialLastGrowthMs.clear();
        return;
    }
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    bool anyActive = false;
    for (int i = 0; i < m_visible.size(); ++i) {
        FileEntry& e = m_visible[i];
        if (!e.isPartialDownload || !e.isDownloadingActively)
            continue;
        QFileInfo fi(e.path);
        fi.refresh();
        if (!fi.exists()) {
            m_partialLastSizes.remove(e.path);
            m_partialLastGrowthMs.remove(e.path);
            continue;
        }
        const qint64 newSize = fi.size();
        const QDateTime newMod = fi.lastModified();
        const qint64 prevSize = m_partialLastSizes.contains(e.path) ? m_partialLastSizes.value(e.path) : e.size;
        bool grew = (newSize > prevSize);
        if (!grew && newMod.isValid() && e.modified.isValid() && newMod > e.modified)
            grew = true;
        m_partialLastSizes.insert(e.path, newSize);
        if (grew)
            m_partialLastGrowthMs.insert(e.path, nowMs);
        else if (!m_partialLastGrowthMs.contains(e.path))
            m_partialLastGrowthMs.insert(e.path, e.lastGrowthMs);
        const qint64 lastGrowth = m_partialLastGrowthMs.value(e.path);
        const bool active = (lastGrowth > 0 && (nowMs - lastGrowth) <= 3000);
        bool changed = false;
        QList<int> roles;
        if (newSize != e.size) {
            e.size = newSize;
            e.formattedSize = formatBytes(newSize);
            roles << SizeRole << FormattedSizeRole;
            changed = true;
        }
        if (newMod.isValid() && newMod != e.modified) {
            e.modified = newMod;
            e.formattedDate = formatDateTime(newMod);
            roles << ModifiedRole << FormattedDateRole;
            changed = true;
        }
        if (active != e.isDownloadingActively) {
            e.isDownloadingActively = active;
            roles << IsDownloadingActivelyRole;
            changed = true;
        }
        if (changed) {
            const QModelIndex idx = index(i, 0);
            emit dataChanged(idx, idx, roles);
        }
        if (active) {
            anyActive = true;
        } else {
            // Stop polling this paused/stalled file and free its tracking state;
            // watch only this file via inotify so a later resume wakes it up instantly.
            m_partialLastSizes.remove(e.path);
            m_partialLastGrowthMs.remove(e.path);
            if (!m_partialWatcher.files().contains(e.path))
                m_partialWatcher.addPath(e.path);
        }
    }
    if (!anyActive) {
        m_partialPollTimer.stop();
        m_partialLastSizes.clear();
        m_partialLastGrowthMs.clear();
    }
}

QString FileModel::stripExtension(const QString& name, bool isDir) {
    if (isDir)
        return name;
    static const QStringList kCompound = {
        QStringLiteral(".tar.gz"), QStringLiteral(".tar.xz"), QStringLiteral(".tar.bz2"),
        QStringLiteral(".tar.zst"), QStringLiteral(".tar.lz"), QStringLiteral(".tar.lzma"),
    };
    for (const QString& sfx : kCompound) {
        if (name.endsWith(sfx, Qt::CaseInsensitive) && name.size() > sfx.size())
            return name.left(name.size() - sfx.size());
    }
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot > 0) {
        const QString ext = name.mid(dot + 1);
        const bool hasLetter = std::any_of(ext.cbegin(), ext.cend(), [](QChar ch) { return ch.isLetter(); });
        if (!ext.isEmpty() && ext.size() <= 12 && !ext.contains(QLatin1Char(' ')) &&
            ext.at(0).isLetterOrNumber() && hasLetter) {
            return name.left(dot);
        }
    }
    return name;
}

void FileModel::setTreeEnabled(bool enabled) {
    if (m_treeEnabled == enabled)
        return;
    m_treeEnabled = enabled;
    if (!enabled) {
        m_expandedPaths.clear();
        m_treeChildren.clear();
        m_treeLoadingPaths.clear();
        ++m_treeGen;
    }
    emit treeEnabledChanged();
    if (enabled && !m_probedTreeChildren && !m_allEntries.isEmpty() && !m_loadInFlight) {
        m_incrementalReload = true;
        startLoad(false);
    } else {
        applyFilterAndSort(true);
    }
}

void FileModel::toggleExpanded(int index) {
    if (!m_treeEnabled || index < 0 || index >= m_visible.size())
        return;
    const FileEntry& e = m_visible.at(index);
    if (!e.isDir)
        return;
    if (m_expandedPaths.contains(e.path))
        collapseFolder(index);
    else
        expandFolder(index);
}

void FileModel::insertTreeChildrenIncremental(const QString& dirPath) {
    if (!m_treeEnabled || !m_expandedPaths.contains(dirPath) || !m_treeChildren.contains(dirPath))
        return;
    const int parentIdx = indexOfPath(dirPath);
    if (parentIdx < 0 || parentIdx >= m_visible.size())
        return;
    const int parentDepth = m_visible.at(parentIdx).treeDepth;
    if (parentDepth >= 12)
        return;
    if (parentIdx + 1 < m_visible.size() && m_visible.at(parentIdx + 1).treeDepth > parentDepth)
        return;

    const QList<FileEntry> kids = buildFilteredSortedLevel(m_treeChildren.value(dirPath), parentDepth + 1);
    if (kids.isEmpty()) {
        m_expandedPaths.remove(dirPath);
        const QModelIndex pmi = this->index(parentIdx, 0);
        emit dataChanged(pmi, pmi, { IsExpandedRole, GroupFirstRole, GroupLastRole, SelectedPrevRole, SelectedNextRole });
        if (parentIdx > 0) {
            const QModelIndex prevMi = this->index(parentIdx - 1, 0);
            emit dataChanged(prevMi, prevMi, { GroupLastRole, SelectedNextRole });
        }
        return;
    }

    const int inserted = static_cast<int>(kids.size());
    beginInsertRows(QModelIndex(), parentIdx + 1, parentIdx + inserted);
    for (int i = 0; i < inserted; ++i)
        m_visible.insert(parentIdx + 1 + i, kids.at(i));
    if (m_anchorIndex > parentIdx)
        m_anchorIndex += inserted;
    endInsertRows();
    emit countChanged();

    const QModelIndex pmi = this->index(parentIdx, 0);
    emit dataChanged(pmi, pmi, { IsExpandedRole, GroupFirstRole, GroupLastRole, SelectedPrevRole, SelectedNextRole });
    if (parentIdx > 0) {
        const QModelIndex prevMi = this->index(parentIdx - 1, 0);
        emit dataChanged(prevMi, prevMi, { GroupLastRole, SelectedNextRole });
    }
    const int afterIdx = parentIdx + inserted + 1;
    if (afterIdx < m_visible.size()) {
        const QModelIndex afterMi = this->index(afterIdx, 0);
        emit dataChanged(afterMi, afterMi, { GroupFirstRole, SelectedPrevRole });
    }
}

void FileModel::expandFolder(int index) {
    if (!m_treeEnabled || index < 0 || index >= m_visible.size())
        return;
    const FileEntry& e = m_visible.at(index);
    const bool hasKids = m_showHidden ? (e.childFlags != 0) : ((e.childFlags & 0x01) != 0);
    if (!e.isDir || !hasKids || isTrash() || isRecent() || isArchive() || e.treeDepth >= 12)
        return;
    const QString targetPath = e.path;
    if (m_expandedPaths.contains(targetPath))
        return;
    m_expandedPaths.insert(targetPath);
    const QModelIndex mi = this->index(index, 0);
    emit dataChanged(mi, mi, { IsExpandedRole, GroupFirstRole, GroupLastRole, SelectedPrevRole, SelectedNextRole });
    if (index > 0) {
        const QModelIndex prevMi = this->index(index - 1, 0);
        emit dataChanged(prevMi, prevMi, { GroupLastRole, SelectedNextRole });
    }
    if (index + 1 < m_visible.size()) {
        const QModelIndex nextMi = this->index(index + 1, 0);
        emit dataChanged(nextMi, nextMi, { GroupFirstRole, SelectedPrevRole });
    }
    if (m_treeChildren.contains(targetPath)) {
        insertTreeChildrenIncremental(targetPath);
        return;
    }
    loadTreeChildren(targetPath);
}

void FileModel::collapseFolder(int index) {
    if (index < 0 || index >= m_visible.size())
        return;
    const FileEntry e = m_visible.at(index);
    if (!e.isDir || !m_expandedPaths.contains(e.path))
        return;

    const int parentDepth = e.treeDepth;
    const QString prefix = e.path + QLatin1Char('/');
    for (auto it = m_expandedPaths.begin(); it != m_expandedPaths.end();) {
        if (*it == e.path || it->startsWith(prefix))
            it = m_expandedPaths.erase(it);
        else
            ++it;
    }
    for (auto it = m_treeChildren.begin(); it != m_treeChildren.end();) {
        if (it.key() == e.path || it.key().startsWith(prefix))
            it = m_treeChildren.erase(it);
        else
            ++it;
    }

    int removeEnd = index;
    while (removeEnd + 1 < m_visible.size() && m_visible.at(removeEnd + 1).treeDepth > parentDepth)
        ++removeEnd;

    bool selChanged = false;
    if (removeEnd > index) {
        const int removeCount = removeEnd - index;
        for (int j = index + 1; j <= removeEnd; ++j) {
            if (m_selectedPaths.remove(m_visible.at(j).path))
                selChanged = true;
        }
        if (m_anchorIndex > index && m_anchorIndex <= removeEnd)
            m_anchorIndex = index;
        else if (m_anchorIndex > removeEnd)
            m_anchorIndex -= removeCount;

        beginRemoveRows(QModelIndex(), index + 1, removeEnd);
        m_visible.remove(index + 1, removeCount);
        endRemoveRows();
        emit countChanged();
    }

    const QModelIndex mi = this->index(index, 0);
    emit dataChanged(mi, mi, { IsExpandedRole, GroupFirstRole, GroupLastRole, SelectedPrevRole, SelectedNextRole });
    if (index > 0) {
        const QModelIndex prevMi = this->index(index - 1, 0);
        emit dataChanged(prevMi, prevMi, { GroupLastRole, SelectedNextRole });
    }
    if (index + 1 < m_visible.size()) {
        const QModelIndex nextMi = this->index(index + 1, 0);
        emit dataChanged(nextMi, nextMi, { GroupFirstRole, SelectedPrevRole });
    }
    if (selChanged)
        notifySelectionChanged();
}

void FileModel::collapseAll() {
    if (m_expandedPaths.isEmpty())
        return;
    m_expandedPaths.clear();
    m_treeChildren.clear();
    m_treeLoadingPaths.clear();
    ++m_treeGen;
    applyFilterAndSort(true);
}

void FileModel::loadTreeChildren(const QString& dirPath) {
    if (dirPath.isEmpty() || m_treeLoadingPaths.contains(dirPath))
        return;
    m_treeLoadingPaths.insert(dirPath);
    const quint64 treeGen = m_treeGen;
    QPointer<FileModel> self(this);

    QThreadPool::globalInstance()->start([self, dirPath, treeGen]() {
        QMimeDatabase mimeDb;
        QList<FileEntry> entries;
        const QDir dir(dirPath);
        const QHash<QString, QString> stdPlaceIcons = buildStdPlaceIcons();
        if (dir.exists()) {
            const QFileInfoList list = dir.entryInfoList(
                QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
            entries.reserve(list.size());
            for (const QFileInfo& fi : list)
                entries.append(buildEntry(fi, mimeDb, stdPlaceIcons, true));
        }
        if (!self)
            return;
        QMetaObject::invokeMethod(self, [self, dirPath, treeGen, entries = std::move(entries)]() mutable {
            if (!self)
                return;
            self->m_treeLoadingPaths.remove(dirPath);
            if (treeGen != self->m_treeGen || !self->m_treeEnabled || !self->m_expandedPaths.contains(dirPath))
                return;
            self->m_treeChildren.insert(dirPath, std::move(entries));
            self->insertTreeChildrenIncremental(dirPath);
        }, Qt::QueuedConnection);
    });
}

void FileModel::setShowFileExtensions(bool show) {
    if (m_showFileExtensions == show)
        return;
    m_showFileExtensions = show;
    emit showFileExtensionsChanged();
    if (!m_visible.isEmpty())
        emit dataChanged(index(0, 0), index(static_cast<int>(m_visible.size()) - 1, 0),
            { DisplayNameRole, BaseNameRole, ExtensionRole });
    emit selectionChanged();
}

bool FileModel::isMediaHomeFolder(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || clean == QLatin1String("trash:///") || clean == QLatin1String("recent:///") ||
        ArchiveHelper::isArchiveUri(path)) {
        return false;
    }
    const QString pic = AppController::resolveStandardPlacePath(QStringLiteral("pictures"));
    const QString vid = AppController::resolveStandardPlacePath(QStringLiteral("videos"));
    if (!pic.isEmpty() && clean == QDir::cleanPath(pic))
        return true;
    if (!vid.isEmpty() && clean == QDir::cleanPath(vid))
        return true;
    return false;
}

bool FileModel::predominantlyMedia() const {
    if (isTrash() || isArchive() || isRecent())
        return false;
    if (isMediaHomeFolder(m_path))
        return true;
    int totalFiles = 0;
    int visualFiles = 0;
    for (const FileEntry& e : std::as_const(m_allEntries)) {
        if (m_pendingDeletedPaths.contains(e.path))
            continue;
        if (!m_showHidden && e.isHidden)
            continue;
        if (e.isDir)
            continue;
        ++totalFiles;
        if (isVisualMediaEntry(e.mimeType, e.suffix))
            ++visualFiles;
    }
    return totalFiles > 0 && (visualFiles * 100) > (totalFiles * 80);
}

QVariantList FileModel::mediaEntries(const QString& kind) const {
    QVariantList out;
    if (isArchive())
        return out;
    const bool wantVisual = (kind == QLatin1String("visual"));
    const bool wantAudio = (kind == QLatin1String("audio"));
    for (const FileEntry& e : std::as_const(m_visible)) {
        if (e.isDir)
            continue;
        if (wantVisual && isVisualMediaEntry(e.mimeType, e.suffix)) {
            const bool isVid = e.mimeType.startsWith(QLatin1String("video/")) ||
                               QSet<QString>{ QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("webm"),
                                   QStringLiteral("mov"), QStringLiteral("avi"), QStringLiteral("m4v"),
                                   QStringLiteral("wmv"), QStringLiteral("flv") }
                                   .contains(e.suffix.toLower());
            out.append(QVariantMap{
                { QStringLiteral("path"), e.path },
                { QStringLiteral("name"), e.name },
                { QStringLiteral("displayName"), m_showFileExtensions ? e.name : stripExtension(e.name, false) },
                { QStringLiteral("mimeType"), e.mimeType },
                { QStringLiteral("iconName"), e.iconName },
                { QStringLiteral("isVideo"), isVid },
            });
        } else if (wantAudio && isAudioMediaEntry(e.mimeType, e.suffix)) {
            out.append(QVariantMap{
                { QStringLiteral("path"), e.path },
                { QStringLiteral("name"), e.name },
                { QStringLiteral("displayName"), m_showFileExtensions ? e.name : stripExtension(e.name, false) },
                { QStringLiteral("mimeType"), e.mimeType },
                { QStringLiteral("iconName"), e.iconName },
            });
        }
    }
    return out;
}

void FileModel::hidePaths(const QStringList& paths) {
    if (paths.isEmpty())
        return;
    bool anyAdded = false;
    for (const QString& raw : paths) {
        const QString clean = raw.endsWith(QLatin1String(":///")) ? raw : QDir::cleanPath(raw);
        if (!clean.isEmpty() && !m_pendingDeletedPaths.contains(clean)) {
            m_pendingDeletedPaths.insert(clean);
            anyAdded = true;
        }
    }
    if (!anyAdded)
        return;

    bool removedAny = false;
    for (int i = static_cast<int>(m_visible.size()) - 1; i >= 0; --i) {
        if (m_pendingDeletedPaths.contains(m_visible.at(i).path)) {
            beginRemoveRows(QModelIndex(), i, i);
            m_selectedPaths.remove(m_visible.at(i).path);
            m_visible.removeAt(i);
            endRemoveRows();
            removedAny = true;
        }
    }
    if (removedAny) {
        if (m_anchorIndex >= m_visible.size())
            m_anchorIndex = m_visible.isEmpty() ? -1 : 0;
        emit countChanged();
        notifySelectionChanged();
    }
}

void FileModel::clearHiddenPaths() {
    if (m_pendingDeletedPaths.isEmpty())
        return;
    m_pendingDeletedPaths.clear();
}

} // namespace nest::core
