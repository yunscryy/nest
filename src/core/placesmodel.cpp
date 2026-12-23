#include "placesmodel.hpp"

#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdbusinterface.h>
#include <qdbusmessage.h>
#include <qdbusmetatype.h>
#include <qdbusextratypes.h>
#include <qdbuspendingcall.h>
#include <qdbuspendingreply.h>
#include <qdbusreply.h>
#include <qdbusunixfiledescriptor.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qelapsedtimer.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qpointer.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qset.h>
#include <qstandardpaths.h>
#include <qstorageinfo.h>
#include <qthread.h>
#include <qthreadpool.h>
#include <qtimer.h>
#include <qurl.h>

#include <cerrno>
#include <cstring>
#include <functional>
#include <unistd.h>
#include <memory>

#include "appcontroller.hpp"
#include "fileopsmanager.hpp"
#include "formatutils.hpp"
#include "i18n.hpp"
#include "trashhelper.hpp"

using UDisksInterfaceMap = QMap<QString, QVariantMap>;
using UDisksObjectMap = QMap<QDBusObjectPath, UDisksInterfaceMap>;
Q_DECLARE_METATYPE(UDisksInterfaceMap)
Q_DECLARE_METATYPE(UDisksObjectMap)

namespace nest::core {

namespace {

bool isUserCancelledAuthError(const QString& name, const QString& message) {
    const QString combined = (name + QLatin1Char(' ') + message).toLower();
    return combined.contains(QLatin1String("notauthorizeddismissed")) ||
           combined.contains(QLatin1String("dismissed")) ||
           combined.contains(QLatin1String("cancelled")) ||
           combined.contains(QLatin1String("canceled")) ||
           (combined.contains(QLatin1String("not authorized")) && combined.contains(QLatin1String("dialog")));
}

QString gvfsRootDir() {
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        runtime = QStringLiteral("/run/user/%1").arg(::getuid());
    return runtime + QStringLiteral("/gvfs");
}

QString runMediaUserDir() {
    const QString user = qEnvironmentVariable("USER");
    return user.isEmpty() ? QString() : (QStringLiteral("/run/media/") + user);
}

QString sanitizeVfatLabel(const QString& raw) {
    static const QHash<ushort, const char*> kCyrMap = {
        { 0x0410, "A" },  { 0x0411, "B" },   { 0x0412, "V" },  { 0x0413, "G" },  { 0x0414, "D" },
        { 0x0415, "E" },  { 0x0401, "E" },   { 0x0416, "ZH" }, { 0x0417, "Z" },  { 0x0418, "I" },
        { 0x0419, "Y" },  { 0x041A, "K" },   { 0x041B, "L" },  { 0x041C, "M" },  { 0x041D, "N" },
        { 0x041E, "O" },  { 0x041F, "P" },   { 0x0420, "R" },  { 0x0421, "S" },  { 0x0422, "T" },
        { 0x0423, "U" },  { 0x0424, "F" },   { 0x0425, "H" },  { 0x0426, "TS" }, { 0x0427, "CH" },
        { 0x0428, "SH" }, { 0x0429, "SCH" }, { 0x042A, "" },   { 0x042B, "Y" },  { 0x042C, "" },
        { 0x042D, "E" },  { 0x042E, "YU" },  { 0x042F, "YA" },
        { 0x0406, "I" },  { 0x0407, "YI" },  { 0x0404, "YE" }, { 0x0490, "G" },
    };
    const QString upper = raw.trimmed().toUpper();
    QString ascii;
    ascii.reserve(upper.size());
    for (QChar ch : upper) {
        if (const char* repl = kCyrMap.value(ch.unicode(), nullptr)) {
            ascii += QLatin1String(repl);
            continue;
        }
        if (ch.unicode() > 0x7E) {
            const QString decomp = ch.decomposition();
            if (!decomp.isEmpty() && decomp.at(0).unicode() >= 0x20 && decomp.at(0).unicode() <= 0x7E)
                ch = decomp.at(0);
            else
                continue;
        }
        const ushort uc = ch.unicode();
        if (uc < 0x20 || uc > 0x7E)
            continue;
        static constexpr char kForbidden[] = "*?.,;:/\\|+=<>[]\"";
        bool bad = false;
        for (char f : kForbidden) {
            if (f != '\0' && uc == static_cast<ushort>(f)) {
                bad = true;
                break;
            }
        }
        if (bad)
            ascii += QLatin1Char(' ');
        else
            ascii += ch;
    }
    return ascii.simplified().left(11).trimmed();
}

QString formatGvfsDisplayName(const QString& rawName) {
    QString s = QUrl::fromPercentEncoding(rawName.toUtf8());
    const int eq = s.indexOf(QLatin1Char('='));
    if (eq >= 0) {
        s = s.mid(eq + 1);
        const int comma = s.indexOf(QLatin1Char(','));
        if (comma > 0)
            s = s.left(comma);
    }
    s.replace(QLatin1Char('_'), QLatin1Char(' '));
    return s.trimmed().isEmpty() ? rawName : s.trimmed();
}

bool isPseudoFs(const QByteArray& fsType, const QString& mountPoint) {
    static const QSet<QByteArray> kIgnoredFs = {
        "proc", "sysfs", "tmpfs", "devtmpfs", "devpts", "cgroup", "cgroup2", "squashfs",
        "overlay", "autofs", "efivarfs", "tracefs", "securityfs", "pstore", "bpf", "configfs",
        "fusectl", "hugetlbfs", "mqueue", "ramfs", "debugfs", "nsfs", "fuse.portal", "fuse.gvfsd-fuse",
        "fuse.AppImage", "fuse.appimage", "fuse.squashfuse", "fuse.fuse-overlayfs", "fuse.encfs",
        "fuse.cryfs", "fuse.gocryptfs", "fuse.rclone", "fuse.sshfs", "fuse.s3fs", "fuse.fuseiso",
        "binfmt_misc", "rpc_pipefs",
    };
    const QString gvfsRoot = gvfsRootDir();
    if (mountPoint.startsWith(gvfsRoot + QLatin1Char('/')) && mountPoint.size() > gvfsRoot.size() + 1)
        return false;
    if (kIgnoredFs.contains(fsType))
        return true;

    const QString mpName = QFileInfo(mountPoint).fileName();
    if (mpName.startsWith(QLatin1String(".mount_")))
        return true;

    const QString tmpBase = QDir::cleanPath(QDir::tempPath());
    if (mountPoint == QLatin1String("/tmp") || mountPoint.startsWith(QLatin1String("/tmp/")) ||
        (!tmpBase.isEmpty() && (mountPoint == tmpBase || mountPoint.startsWith(tmpBase + QLatin1Char('/'))))) {
        return true;
    }

    if (mountPoint.startsWith(QLatin1String("/snap/")) || mountPoint.startsWith(QLatin1String("/sys")) ||
        mountPoint.startsWith(QLatin1String("/proc")) || mountPoint.startsWith(QLatin1String("/dev")) ||
        mountPoint.startsWith(QLatin1String("/run/user/")) || mountPoint == gvfsRoot) {
        return true;
    }

    if (fsType.startsWith("fuse.") && !mountPoint.startsWith(QLatin1String("/media/")) &&
        !mountPoint.startsWith(QLatin1String("/run/media/")) &&
        !mountPoint.startsWith(QLatin1String("/mnt/"))) {
        // Temporary FUSE app mounts (e.g., AppImage / portal / runtime helper mounts)
        if (mpName.startsWith(QLatin1Char('.')))
            return true;
    }
    return false;
}

bool isAutoHiddenMountPoint(const QString& mountPoint) {
    return mountPoint == QLatin1String("/boot") ||
           mountPoint == QLatin1String("/boot/efi") ||
           mountPoint == QLatin1String("/efi");
}

QString extractPreferredMountPoint(const QVariant& mountPointsVar) {
    QStringList all;
    // UDisks2 Filesystem.MountPoints has D-Bus signature aay (array of null-terminated byte arrays)
    if (mountPointsVar.canConvert<QList<QByteArray>>()) {
        const auto list = mountPointsVar.value<QList<QByteArray>>();
        for (QByteArray raw : list) {
            while (raw.endsWith('\0'))
                raw.chop(1);
            if (!raw.isEmpty())
                all.append(QFile::decodeName(raw));
        }
    } else {
        const QDBusArgument arg = mountPointsVar.value<QDBusArgument>();
        if (arg.currentType() == QDBusArgument::ArrayType) {
            arg.beginArray();
            while (!arg.atEnd()) {
                QByteArray entry;
                arg >> entry;
                while (entry.endsWith('\0'))
                    entry.chop(1);
                if (!entry.isEmpty())
                    all.append(QFile::decodeName(entry));
            }
            arg.endArray();
        }
    }
    if (all.isEmpty())
        return {};
    if (all.contains(QStringLiteral("/")))
        return QStringLiteral("/");
    std::sort(all.begin(), all.end(), [](const QString& a, const QString& b) {
        return a.size() < b.size();
    });
    return all.first();
}

QString canonicalDevicePath(const QString& dev) {
    if (dev.isEmpty() || !dev.startsWith(QLatin1Char('/')))
        return dev;
    const QString canon = QFileInfo(dev).canonicalFilePath();
    return canon.isEmpty() ? dev : canon;
}

} // namespace

PlacesModel::PlacesModel(QObject* parent)
    : QObject(parent) {
    qDBusRegisterMetaType<UDisksInterfaceMap>();
    qDBusRegisterMetaType<UDisksObjectMap>();

    const QString configHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    m_bookmarksFile = configHome + QStringLiteral("/gtk-3.0/bookmarks");

    m_driveDebounce.setSingleShot(true);
    m_driveDebounce.setInterval(250);
    connect(&m_driveDebounce, &QTimer::timeout, this, &PlacesModel::refreshDrives);

    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString&) {
        setupWatchers();
        refreshBookmarks();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString& dir) {
        const QString gvfsRoot = gvfsRootDir();
        const QString mediaUser = runMediaUserDir();
        if (dir == gvfsRoot || (!mediaUser.isEmpty() && dir == mediaUser) ||
            dir == QLatin1String("/run/media") || dir == QLatin1String("/media")) {
            setupWatchers();
            scheduleDriveRefresh();
        } else if (dir == TrashHelper::filesDir()) {
            refreshPlaces();
        } else {
            setupWatchers();
            refreshBookmarks();
        }
    });

    auto sysBus = QDBusConnection::systemBus();
    if (sysBus.isConnected()) {
        sysBus.connect(QStringLiteral("org.freedesktop.UDisks2"), QStringLiteral("/org/freedesktop/UDisks2"),
            QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("InterfacesAdded"), this,
            SLOT(onDbusDriveSignal(QDBusMessage)));
        sysBus.connect(QStringLiteral("org.freedesktop.UDisks2"), QStringLiteral("/org/freedesktop/UDisks2"),
            QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("InterfacesRemoved"), this,
            SLOT(onDbusDriveSignal(QDBusMessage)));
        sysBus.connect(QStringLiteral("org.freedesktop.UDisks2"), QString(),
            QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"), this,
            SLOT(onDbusDriveSignal(QDBusMessage)));
        m_udisksWatcher = new QDBusServiceWatcher(QStringLiteral("org.freedesktop.UDisks2"), sysBus,
            QDBusServiceWatcher::WatchForRegistration, this);
        connect(m_udisksWatcher, &QDBusServiceWatcher::serviceRegistered, this, &PlacesModel::scheduleDriveRefresh);
    }

    auto sessBus = QDBusConnection::sessionBus();
    if (sessBus.isConnected()) {
        sessBus.connect(QStringLiteral("org.gtk.vfs.Daemon"), QStringLiteral("/org/gtk/vfs/mounttracker"),
            QStringLiteral("org.gtk.vfs.MountTracker"), QStringLiteral("Mounted"), this,
            SLOT(onDbusDriveSignal(QDBusMessage)));
        sessBus.connect(QStringLiteral("org.gtk.vfs.Daemon"), QStringLiteral("/org/gtk/vfs/mounttracker"),
            QStringLiteral("org.gtk.vfs.MountTracker"), QStringLiteral("Unmounted"), this,
            SLOT(onDbusDriveSignal(QDBusMessage)));
        for (const QString& sig : { QStringLiteral("VolumeAdded"), QStringLiteral("VolumeRemoved"),
                 QStringLiteral("VolumeChanged"), QStringLiteral("MountAdded"), QStringLiteral("MountRemoved") }) {
            sessBus.connect(QString(), QStringLiteral("/org/gtk/Private/RemoteVolumeMonitor"),
                QStringLiteral("org.gtk.Private.RemoteVolumeMonitor"), sig, this,
                SLOT(onDbusDriveSignal(QDBusMessage)));
        }
    }

    setupWatchers();
    refreshPlaces();
    connect(AppController::instance(), &AppController::bookmarkIconsChanged, this, &PlacesModel::refreshBookmarks);
    refreshBookmarks();
    refreshDrives();

    connect(I18n::instance(), &I18n::languageChanged, this, [this]() {
        refreshPlaces();
        refreshDrives();
    });
    connect(AppController::instance(), &AppController::sidebarPlacesConfigChanged, this, &PlacesModel::refreshPlaces);
    connect(AppController::instance(), &AppController::sidebarDrivesConfigChanged, this, &PlacesModel::refreshDrives);
}

void PlacesModel::scheduleDriveRefresh() {
    m_driveDebounce.start();
}

void PlacesModel::onDbusDriveSignal(const QDBusMessage& msg) {
    if (m_formatJobId > 0 && m_fileOps) {
        auto pushProgress = [this]() {
            QString detail = m_formatTargetFs.toUpper();
            if (m_formatOp == QLatin1String("format-erase"))
                detail += QStringLiteral(" · Zero-fill");
            else if (m_formatOp == QLatin1String("format-mkfs"))
                detail += QStringLiteral(" · mkfs");
            const QString speedStr = (m_formatRate > 0)
                ? (formatBytes(static_cast<qint64>(m_formatRate)) + QStringLiteral("/s"))
                : QString();
            m_fileOps->updateExternalJob(m_formatJobId, detail, m_formatProgress, speedStr, !m_formatProgressValid);
        };

        const QString member = msg.member();
        if (member == QLatin1String("InterfacesAdded") && msg.arguments().size() >= 2) {
            const QString objPath = msg.arguments().at(0).value<QDBusObjectPath>().path();
            if (objPath.startsWith(QLatin1String("/org/freedesktop/UDisks2/jobs/"))) {
                const UDisksInterfaceMap ifaces = qdbus_cast<UDisksInterfaceMap>(msg.arguments().at(1));
                if (ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Job"))) {
                    const QVariantMap jp = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Job"));
                    const QList<QDBusObjectPath> objs = qdbus_cast<QList<QDBusObjectPath>>(jp.value(QStringLiteral("Objects")));
                    const QString op = jp.value(QStringLiteral("Operation")).toString();
                    const bool matchesObj = objs.contains(QDBusObjectPath(m_formatTargetObj))
                        || op.startsWith(QLatin1String("format-"));
                    if (matchesObj) {
                        m_formatUdisksJobPath = objPath;
                        m_formatOp = op;
                        m_formatProgressValid = jp.value(QStringLiteral("ProgressValid")).toBool();
                        m_formatProgress = jp.value(QStringLiteral("Progress")).toDouble();
                        m_formatRate = jp.value(QStringLiteral("Rate")).toULongLong();
                        pushProgress();
                    }
                }
            }
        } else if (member == QLatin1String("PropertiesChanged") && !m_formatUdisksJobPath.isEmpty()
                   && msg.path() == m_formatUdisksJobPath && msg.arguments().size() >= 2) {
            if (msg.arguments().at(0).toString() == QLatin1String("org.freedesktop.UDisks2.Job")) {
                const QVariantMap ch = qdbus_cast<QVariantMap>(msg.arguments().at(1));
                if (ch.contains(QStringLiteral("Operation")))
                    m_formatOp = ch.value(QStringLiteral("Operation")).toString();
                if (ch.contains(QStringLiteral("ProgressValid")))
                    m_formatProgressValid = ch.value(QStringLiteral("ProgressValid")).toBool();
                if (ch.contains(QStringLiteral("Progress")))
                    m_formatProgress = ch.value(QStringLiteral("Progress")).toDouble();
                if (ch.contains(QStringLiteral("Rate")))
                    m_formatRate = ch.value(QStringLiteral("Rate")).toULongLong();
                pushProgress();
                return;
            }
        } else if (member == QLatin1String("InterfacesRemoved") && !m_formatUdisksJobPath.isEmpty()
                   && msg.arguments().size() >= 1) {
            const QString objPath = msg.arguments().at(0).value<QDBusObjectPath>().path();
            if (objPath == m_formatUdisksJobPath)
                m_formatUdisksJobPath.clear();
        }
    }

    if (msg.member() == QLatin1String("PropertiesChanged")
        && msg.path().startsWith(QLatin1String("/org/freedesktop/UDisks2/jobs/"))) {
        return;
    }
    m_driveDebounce.start();
}

void PlacesModel::setBookmarksFileOverride(const QString& filePath) {
    m_bookmarksFile = filePath;
    setupWatchers();
    refreshBookmarks();
}

void PlacesModel::setupWatchers() {
    const QStringList current = m_watcher.files() + m_watcher.directories();
    if (!current.isEmpty())
        m_watcher.removePaths(current);

    if (!m_bookmarksFile.isEmpty()) {
        const QFileInfo fi(m_bookmarksFile);
        if (fi.exists())
            m_watcher.addPath(m_bookmarksFile);
        if (fi.dir().exists())
            m_watcher.addPath(fi.dir().absolutePath());
    }

    const QString trashFiles = TrashHelper::filesDir();
    if (QFileInfo::exists(trashFiles))
        m_watcher.addPath(trashFiles);

    for (const QString& p : { gvfsRootDir(), runMediaUserDir(), QStringLiteral("/run/media"), QStringLiteral("/media") }) {
        if (!p.isEmpty() && QFileInfo::exists(p))
            m_watcher.addPath(p);
    }
}

void PlacesModel::refreshPlaces() {
    QVariantList list;
    QSet<QString> seenPaths;

    const QVariantList cfg = AppController::instance()->sidebarPlacesConfig();
    for (const QVariant& itemVar : cfg) {
        const QVariantMap item = itemVar.toMap();
        if (!item.value(QStringLiteral("enabled")).toBool())
            continue;
        const QString id = item.value(QStringLiteral("id")).toString();
        const QString label = item.value(QStringLiteral("label")).toString();
        const QString path = item.value(QStringLiteral("path")).toString();
        const QString icon = item.value(QStringLiteral("icon")).toString();
        if (path.isEmpty())
            continue;
        const bool isTrash = (path == QLatin1String("trash:///"));
        const bool isVirtual = isTrash || (path == QLatin1String("recent:///"));
        if ((!isVirtual && !QFileInfo(path).isDir()) || seenPaths.contains(path))
            continue;
        seenPaths.insert(path);
        int badge = 0;
        if (isTrash) {
            m_trashCount = TrashHelper::itemCount();
            badge = m_trashCount;
        }
        list.append(QVariantMap{
            { QStringLiteral("id"), id },
            { QStringLiteral("label"), label },
            { QStringLiteral("path"), path },
            { QStringLiteral("icon"), icon },
            { QStringLiteral("badgeCount"), badge },
        });
    }

    if (!seenPaths.contains(QStringLiteral("trash:///")))
        m_trashCount = TrashHelper::itemCount();

    m_places = std::move(list);
    emit placesChanged();
}

QList<QPair<QString, QString>> PlacesModel::readBookmarksRaw() const {
    QList<QPair<QString, QString>> items;
    QFile file(m_bookmarksFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return items;

    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        if (line.isEmpty())
            continue;
        const int spaceIdx = line.indexOf(QLatin1Char(' '));
        const QString uri = (spaceIdx > 0) ? line.left(spaceIdx) : line;
        QString label = (spaceIdx > 0) ? line.mid(spaceIdx + 1).trimmed() : QString();

        const QUrl url(uri);
        if (!url.isLocalFile())
            continue;
        const QString localPath = QDir::cleanPath(url.toLocalFile());
        if (label.isEmpty())
            label = QFileInfo(localPath).fileName();
        if (label.isEmpty())
            label = localPath;

        items.append({ localPath, label });
    }
    return items;
}

bool PlacesModel::saveBookmarksList(const QList<QPair<QString, QString>>& items) const {
    const QFileInfo fi(m_bookmarksFile);
    QDir().mkpath(fi.absolutePath());

    QFile file(m_bookmarksFile);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;

    for (const auto& pair : items) {
        const QByteArray urlStr = QUrl::fromLocalFile(pair.first).toEncoded();
        const QString cleanName = QFileInfo(pair.first).fileName();
        if (!pair.second.isEmpty() && pair.second != cleanName) {
            file.write(urlStr + " " + pair.second.toUtf8() + "\n");
        } else {
            file.write(urlStr + "\n");
        }
    }
    return true;
}

void PlacesModel::refreshBookmarks() {
    QVariantList list;
    const auto raw = readBookmarksRaw();
    for (const auto& pair : raw) {
        if (!QFileInfo::exists(pair.first))
            continue;
        const QString customIcon = AppController::instance()->bookmarkIcon(pair.first);
        list.append(QVariantMap{
            { QStringLiteral("label"), pair.second },
            { QStringLiteral("path"), pair.first },
            { QStringLiteral("customIcon"), customIcon },
            { QStringLiteral("icon"), customIcon.isEmpty() ? QStringLiteral("bookmark") : customIcon },
        });
    }
    m_bookmarks = std::move(list);
    emit bookmarksChanged();
}

bool PlacesModel::isBookmarked(const QString& path) const {
    const QString clean = QDir::cleanPath(path);
    const auto raw = readBookmarksRaw();
    for (const auto& pair : raw) {
        if (pair.first == clean)
            return true;
    }
    return false;
}

void PlacesModel::addBookmark(const QString& path, const QString& label) {
    const QString clean = QDir::cleanPath(path);
    const QFileInfo fi(clean);
    if (!fi.exists() || !fi.isDir())
        return;

    auto raw = readBookmarksRaw();
    for (const auto& pair : raw) {
        if (pair.first == clean)
            return;
    }
    const QString finalLabel = label.trimmed().isEmpty() ? fi.fileName() : label.trimmed();
    raw.append({ clean, finalLabel });
    if (saveBookmarksList(raw)) {
        refreshBookmarks();
        setupWatchers();
        emit toastMessage(I18n::instance()->arg1(QStringLiteral("toast_pinned"), finalLabel));
    }
}

void PlacesModel::removeBookmark(const QString& path) {
    const QString clean = QDir::cleanPath(path);
    auto raw = readBookmarksRaw();
    const auto before = raw.size();
    raw.erase(std::remove_if(raw.begin(), raw.end(), [&](const auto& p) { return p.first == clean; }), raw.end());
    if (raw.size() != before && saveBookmarksList(raw)) {
        AppController::instance()->setBookmarkIcon(clean, QString());
        refreshBookmarks();
        emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_bookmark_removed")));
    }
}

QString PlacesModel::bookmarkIcon(const QString& path) const {
    return AppController::instance()->bookmarkIcon(path);
}

void PlacesModel::setBookmarkIcon(const QString& path, const QString& iconName) {
    AppController::instance()->setBookmarkIcon(path, iconName);
}

void PlacesModel::moveBookmark(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_bookmarks.size() ||
        toIndex < 0 || toIndex >= m_bookmarks.size() || fromIndex == toIndex) {
        return;
    }

    const QString fromPath = m_bookmarks.at(fromIndex).toMap().value(QStringLiteral("path")).toString();
    const QString toPath = m_bookmarks.at(toIndex).toMap().value(QStringLiteral("path")).toString();

    auto raw = readBookmarksRaw();
    int rawFrom = -1;
    int rawTo = -1;
    for (int i = 0; i < raw.size(); ++i) {
        if (rawFrom < 0 && raw.at(i).first == fromPath)
            rawFrom = i;
        if (rawTo < 0 && raw.at(i).first == toPath)
            rawTo = i;
    }
    if (rawFrom < 0 || rawTo < 0 || rawFrom == rawTo)
        return;

    raw.move(rawFrom, rawTo);
    if (saveBookmarksList(raw))
        refreshBookmarks();
}

void PlacesModel::movePlace(const QString& fromId, const QString& toId) {
    AppController::instance()->moveSidebarPlaceById(fromId, toId);
}

void PlacesModel::moveDrive(const QString& fromId, const QString& toId) {
    if (fromId.isEmpty() || toId.isEmpty() || fromId == toId)
        return;
    QStringList ids;
    int fromIdx = -1;
    int toIdx = -1;
    for (int i = 0; i < m_drives.size(); ++i) {
        const QString id = m_drives.at(i).toMap().value(QStringLiteral("driveId")).toString();
        if (id.isEmpty())
            continue;
        if (id == fromId)
            fromIdx = ids.size();
        else if (id == toId)
            toIdx = ids.size();
        ids.append(id);
    }
    if (fromIdx >= 0 && toIdx >= 0 && fromIdx != toIdx)
        AppController::instance()->reorderSidebarDrives(ids, fromIdx, toIdx);
}

void PlacesModel::moveEditableDrive(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= m_editableDrives.size() ||
        toIndex < 0 || toIndex >= m_editableDrives.size() || fromIndex == toIndex) {
        return;
    }
    QStringList ids;
    ids.reserve(m_editableDrives.size());
    for (const QVariant& v : std::as_const(m_editableDrives))
        ids.append(v.toMap().value(QStringLiteral("id")).toString());
    AppController::instance()->reorderSidebarDrives(ids, fromIndex, toIndex);
}

void PlacesModel::queryUDisksDrives(QVariantList& outDrives) {
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return;

    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
        QStringLiteral("/org/freedesktop/UDisks2"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
        QStringLiteral("GetManagedObjects"));
    QDBusMessage reply = bus.call(call, QDBus::Block, 600);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        if (!m_udisksRetryScheduled) {
            m_udisksRetryScheduled = true;
            QTimer::singleShot(1500, this, &PlacesModel::scheduleDriveRefresh);
        }
        return;
    }

    const auto objects = qdbus_cast<UDisksObjectMap>(reply.arguments().at(0));
    const auto* t = I18n::instance();
    QSet<QString> seenMounts;
    QSet<QString> seenDevices;

    QHash<QString, QString> backingToCleartext;
    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const UDisksInterfaceMap& ifaces = it.value();
        if (!ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Block")) ||
            !ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Filesystem"))) {
            continue;
        }
        const QVariantMap block = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"));
        const QString backing = block.value(QStringLiteral("CryptoBackingDevice")).value<QDBusObjectPath>().path();
        if (!backing.isEmpty() && backing != QLatin1String("/"))
            backingToCleartext.insert(backing, it.key().path());
    }

    auto decodeBlockDev = [](const QVariantMap& block) {
        QString devPath = QFile::decodeName(block.value(QStringLiteral("Device")).toByteArray());
        while (devPath.endsWith(QLatin1Char('\0')))
            devPath.chop(1);
        return devPath;
    };

    struct DriveMeta {
        bool removable = false;
        bool ejectable = false;
        bool canPowerOff = false;
        qint64 size = 0;
        QString vendorModel;
    };
    auto readDriveMeta = [&objects](const QString& driveObj) -> DriveMeta {
        DriveMeta meta;
        if (!driveObj.isEmpty() && driveObj != QLatin1String("/") && objects.contains(QDBusObjectPath(driveObj))) {
            const QVariantMap drv =
                objects.value(QDBusObjectPath(driveObj)).value(QStringLiteral("org.freedesktop.UDisks2.Drive"));
            const QString busType = drv.value(QStringLiteral("ConnectionBus")).toString().toLower();
            meta.removable = drv.value(QStringLiteral("Removable")).toBool() ||
                             drv.value(QStringLiteral("MediaRemovable")).toBool() ||
                             busType == QLatin1String("usb") ||
                             busType == QLatin1String("sdio") ||
                             busType == QLatin1String("mmc");
            meta.ejectable = drv.value(QStringLiteral("Ejectable")).toBool();
            meta.canPowerOff = drv.value(QStringLiteral("CanPowerOff")).toBool();
            meta.size = drv.value(QStringLiteral("Size")).toLongLong();
            meta.vendorModel = (drv.value(QStringLiteral("Vendor")).toString() + QLatin1Char(' ') +
                                drv.value(QStringLiteral("Model")).toString())
                                   .trimmed();
        }
        return meta;
    };

    auto isSwapPartition = [](const QVariantMap& part, const QByteArray& fsType) {
        if (fsType == QByteArrayLiteral("swap"))
            return true;
        const QString pt = part.value(QStringLiteral("Type")).toString().trimmed().toLower();
        return pt == QLatin1String("0657fd6d-a4ab-43c4-84e5-0933c84b4f4f") ||
               pt == QLatin1String("0x82") || pt == QLatin1String("82");
    };

    auto isSystemReservedPartition = [](const QVariantMap& part, const QByteArray& fsType) {
        if (fsType == QByteArrayLiteral("swap"))
            return true;
        const QString pt = part.value(QStringLiteral("Type")).toString().trimmed().toLower();
        return pt == QLatin1String("c12a7328-f81f-11d2-ba4b-00a0c93ec93b") ||
               pt == QLatin1String("e3c9e316-0b5c-4db8-817d-f92df00215ae") ||
               pt == QLatin1String("0657fd6d-a4ab-43c4-84e5-0933c84b4f4f") ||
               pt == QLatin1String("21686148-6449-6e6f-744e-656564454649") ||
               pt == QLatin1String("0xef") || pt == QLatin1String("ef") ||
               pt == QLatin1String("0x82") || pt == QLatin1String("82");
    };

    const bool showFree = (AppController::instance()->driveSpaceMode() == QLatin1String("free"));

    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const QString objPath = it.key().path();
        const UDisksInterfaceMap& ifaces = it.value();
        const bool hasFs = ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Filesystem"));
        const bool hasEncrypted = ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Encrypted"));
        if ((!hasFs && !hasEncrypted) || !ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Block")))
            continue;

        const QVariantMap block = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"));
        const bool hintIgnore = block.value(QStringLiteral("HintIgnore")).toBool();
        const QString idUsage = block.value(QStringLiteral("IdUsage")).toString();
        const QByteArray fsType = block.value(QStringLiteral("IdType")).toByteArray();
        bool autoHidden = false;
        if (hintIgnore) {
            if (!hasFs || fsType == QByteArrayLiteral("swap") || idUsage != QLatin1String("filesystem"))
                continue;
            autoHidden = true;
        }

        if (hasEncrypted && !hasFs) {
            if (backingToCleartext.contains(objPath))
                continue;
            const QString devPath = decodeBlockDev(block);
            const QString canonDev = canonicalDevicePath(devPath);
            if (!canonDev.isEmpty() && seenDevices.contains(canonDev))
                continue;
            const QString uuid = block.value(QStringLiteral("IdUUID")).toString().trimmed();
            const QString driveId = !uuid.isEmpty()
                ? (QStringLiteral("uuid:") + uuid)
                : (!objPath.isEmpty() ? objPath : (QStringLiteral("dev:") + canonDev));
            const QString driveObj = block.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
            const DriveMeta drvMeta = readDriveMeta(driveObj);
            const QString label = block.value(QStringLiteral("IdLabel")).toString().trimmed();
            const QString hintName = block.value(QStringLiteral("HintName")).toString().trimmed();
            QString displayName = !hintName.isEmpty() ? hintName : (!label.isEmpty() ? label : drvMeta.vendorModel);
            if (displayName.isEmpty())
                displayName = QFileInfo(devPath).fileName();
            if (!canonDev.isEmpty())
                seenDevices.insert(canonDev);
            const qint64 bytesTotal = block.value(QStringLiteral("Size")).toLongLong();

            outDrives.append(QVariantMap{
                { QStringLiteral("driveId"), driveId },
                { QStringLiteral("autoHidden"), autoHidden },
                { QStringLiteral("ejectState"), QString() },
                { QStringLiteral("name"), displayName },
                { QStringLiteral("mountPoint"), QString() },
                { QStringLiteral("devicePath"), devPath },
                { QStringLiteral("dbusObjectPath"), objPath },
                { QStringLiteral("driveObjectPath"), driveObj == QLatin1String("/") ? QString() : driveObj },
                { QStringLiteral("cryptoBackingPath"), objPath },
                { QStringLiteral("isMounted"), false },
                { QStringLiteral("isRemovable"), drvMeta.removable },
                { QStringLiteral("isPhone"), false },
                { QStringLiteral("isUsbOrCard"), drvMeta.removable },
                { QStringLiteral("isLoop"), false },
                { QStringLiteral("isReadOnly"), false },
                { QStringLiteral("ejectable"), drvMeta.ejectable },
                { QStringLiteral("canPowerOff"), drvMeta.canPowerOff },
                { QStringLiteral("encrypted"), true },
                { QStringLiteral("locked"), true },
                { QStringLiteral("bytesTotal"), bytesTotal },
                { QStringLiteral("bytesUsed"), qint64(0) },
                { QStringLiteral("usageRatio"), 0.0 },
                { QStringLiteral("formattedUsage"), t->tr(QStringLiteral("drive_locked")) },
                { QStringLiteral("icon"), QStringLiteral("lock") },
            });
            continue;
        }

        const QVariantMap fs = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Filesystem"));
        const QString mountPoint = extractPreferredMountPoint(fs.value(QStringLiteral("MountPoints")));
        if (!mountPoint.isEmpty() && isPseudoFs(fsType, mountPoint))
            continue;
        if (isAutoHiddenMountPoint(mountPoint))
            autoHidden = true;

        const QString devPath = decodeBlockDev(block);
        const bool isLoop = ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Loop"))
            || devPath.startsWith(QLatin1String("/dev/loop"));
        if (isLoop && mountPoint.isEmpty())
            continue;

        const QString canonDev = canonicalDevicePath(devPath);
        if (!canonDev.isEmpty() && seenDevices.contains(canonDev))
            continue;

        const QString driveObjRaw = block.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
        const QString driveObj = (driveObjRaw == QLatin1String("/")) ? QString() : driveObjRaw;
        const DriveMeta drvMeta = readDriveMeta(driveObj);

        const bool isOpticalFs = (fsType.compare("iso9660", Qt::CaseInsensitive) == 0
            || fsType.compare("udf", Qt::CaseInsensitive) == 0);
        const bool isPhysicalUsb = drvMeta.removable && !isLoop && !devPath.startsWith(QLatin1String("/dev/sr"));
        const bool isReadOnly = !isPhysicalUsb && (block.value(QStringLiteral("ReadOnly")).toBool() || isLoop || isOpticalFs);

        const QString label = block.value(QStringLiteral("IdLabel")).toString().trimmed();
        const QString hintName = block.value(QStringLiteral("HintName")).toString().trimmed();
        const bool hintSystem = block.value(QStringLiteral("HintSystem")).toBool();
        qint64 bytesTotal = block.value(QStringLiteral("Size")).toLongLong();

        if (mountPoint.isEmpty()) {
            if (idUsage != QLatin1String("filesystem"))
                continue;
            const QVariantMap part = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Partition"));
            if (isSwapPartition(part, fsType))
                continue;
            if (isSystemReservedPartition(part, fsType))
                autoHidden = true;
            if (hintSystem && !drvMeta.removable && hintName.isEmpty() && label.isEmpty() &&
                bytesTotal < (512LL * 1024 * 1024)) {
                autoHidden = true;
            }
        }

        if (!canonDev.isEmpty())
            seenDevices.insert(canonDev);

        QString cryptoBacking = block.value(QStringLiteral("CryptoBackingDevice")).value<QDBusObjectPath>().path();
        if (cryptoBacking == QLatin1String("/"))
            cryptoBacking.clear();

        const QString uuid = block.value(QStringLiteral("IdUUID")).toString().trimmed();
        const QString driveId = !uuid.isEmpty()
            ? (QStringLiteral("uuid:") + uuid)
            : (!objPath.isEmpty() ? objPath : (!canonDev.isEmpty() ? (QStringLiteral("dev:") + canonDev) : (QStringLiteral("mp:") + mountPoint)));

        QString displayName = !hintName.isEmpty() ? hintName : (!label.isEmpty() ? label : drvMeta.vendorModel);
        if (mountPoint == QLatin1String("/"))
            displayName = t->tr(QStringLiteral("drive_system"));
        else if (displayName.isEmpty())
            displayName = !mountPoint.isEmpty() ? mountPoint : QFileInfo(devPath).fileName();

        qint64 bytesUsed = 0;
        qint64 bytesFree = 0;
        if (!mountPoint.isEmpty()) {
            seenMounts.insert(mountPoint);
            const QStorageInfo si(mountPoint);
            if (isPhysicalUsb && isOpticalFs) {
                const qint64 imgUsed = (si.isValid() && si.bytesTotal() > 0) ? si.bytesTotal() : bytesTotal;
                bytesTotal = (drvMeta.size > imgUsed) ? drvMeta.size : imgUsed;
                bytesUsed = imgUsed;
                bytesFree = std::max<qint64>(0, bytesTotal - bytesUsed);
            } else if (si.isValid() && si.bytesTotal() > 0) {
                bytesTotal = si.bytesTotal();
                bytesFree = (isLoop || isReadOnly) ? qint64(0) : std::max<qint64>(0, si.bytesAvailable());
                bytesUsed = (isLoop || isReadOnly) ? qint64(0) : std::max<qint64>(0, bytesTotal - bytesFree);
            }
        } else if (isPhysicalUsb && isOpticalFs && drvMeta.size > bytesTotal) {
            bytesTotal = drvMeta.size;
        }

        const qreal ratio = (!isLoop && !isReadOnly && bytesTotal > 0)
            ? static_cast<qreal>(bytesUsed) / static_cast<qreal>(bytesTotal)
            : 0.0;
        const QString usageText =
            !mountPoint.isEmpty()
                ? ((isLoop || isReadOnly)
                    ? formatBytes(bytesTotal)
                    : t->arg2(QStringLiteral("drive_free_of"),
                          formatBytes(showFree ? bytesFree : bytesUsed),
                          formatBytes(bytesTotal)))
                : t->arg1(QStringLiteral("drive_click_mount"), formatBytes(bytesTotal));

        outDrives.append(QVariantMap{
            { QStringLiteral("driveId"), driveId },
            { QStringLiteral("autoHidden"), autoHidden },
            { QStringLiteral("ejectState"), QString() },
            { QStringLiteral("name"), displayName },
            { QStringLiteral("mountPoint"), mountPoint },
            { QStringLiteral("devicePath"), devPath },
            { QStringLiteral("dbusObjectPath"), objPath },
            { QStringLiteral("driveObjectPath"), driveObj },
            { QStringLiteral("cryptoBackingPath"), cryptoBacking },
            { QStringLiteral("isMounted"), !mountPoint.isEmpty() },
            { QStringLiteral("isRemovable"), drvMeta.removable },
            { QStringLiteral("isPhone"), false },
            { QStringLiteral("isUsbOrCard"), drvMeta.removable && !isLoop },
            { QStringLiteral("isLoop"), isLoop },
            { QStringLiteral("isReadOnly"), isReadOnly },
            { QStringLiteral("ejectable"), drvMeta.ejectable },
            { QStringLiteral("canPowerOff"), drvMeta.canPowerOff },
            { QStringLiteral("encrypted"), !cryptoBacking.isEmpty() },
            { QStringLiteral("locked"), false },
            { QStringLiteral("bytesTotal"), bytesTotal },
            { QStringLiteral("bytesUsed"), bytesUsed },
            { QStringLiteral("usageRatio"), ratio },
            { QStringLiteral("formattedUsage"), usageText },
            { QStringLiteral("icon"), (isLoop || (isOpticalFs && !isPhysicalUsb)) ? QStringLiteral("album")
                                      : (drvMeta.removable ? QStringLiteral("usb") : QStringLiteral("hard_drive")) },
        });
    }

    // Add distinct mounted volumes not covered by UDisks2, skipping duplicate Btrfs subvolumes & GVFS
    QList<QStorageInfo> vols = QStorageInfo::mountedVolumes();
    std::sort(vols.begin(), vols.end(), [](const QStorageInfo& a, const QStorageInfo& b) {
        if (a.rootPath() == QLatin1String("/"))
            return true;
        if (b.rootPath() == QLatin1String("/"))
            return false;
        return a.rootPath().size() < b.rootPath().size();
    });

    for (const QStorageInfo& si : vols) {
        if (!si.isValid() || !si.isReady())
            continue;
        const QString mp = si.rootPath();
        const QString canonDev = canonicalDevicePath(QFile::decodeName(si.device()));
        if (seenMounts.contains(mp) || (!canonDev.isEmpty() && seenDevices.contains(canonDev)) ||
            isPseudoFs(si.fileSystemType(), mp)) {
            continue;
        }
        seenMounts.insert(mp);
        if (!canonDev.isEmpty())
            seenDevices.insert(canonDev);

        QString name = (mp == QLatin1String("/")) ? t->tr(QStringLiteral("drive_system")) : si.name();
        if (name.isEmpty())
            name = QFileInfo(mp).fileName();
        if (name.isEmpty())
            name = mp;

        const QString devPath = QFile::decodeName(si.device());
        const QString fsLower = QString::fromLatin1(si.fileSystemType()).toLower();
        const bool isLoop = devPath.startsWith(QLatin1String("/dev/loop"));
        const bool isOpticalFs = (fsLower == QLatin1String("iso9660") || fsLower == QLatin1String("udf"));
        const bool isReadOnly = si.isReadOnly() || isLoop || isOpticalFs;
        const qint64 total = si.bytesTotal();
        const qint64 avail = si.bytesAvailable();
        const qint64 used = (isLoop || isReadOnly) ? qint64(0) : std::max<qint64>(0, total - avail);
        const qreal ratio = (!isLoop && !isReadOnly && total > 0)
            ? static_cast<qreal>(used) / static_cast<qreal>(total)
            : 0.0;
        const QString driveId = !canonDev.isEmpty() ? (QStringLiteral("dev:") + canonDev) : (QStringLiteral("mp:") + mp);

        outDrives.append(QVariantMap{
            { QStringLiteral("driveId"), driveId },
            { QStringLiteral("autoHidden"), isAutoHiddenMountPoint(mp) },
            { QStringLiteral("ejectState"), QString() },
            { QStringLiteral("name"), name },
            { QStringLiteral("mountPoint"), mp },
            { QStringLiteral("devicePath"), devPath },
            { QStringLiteral("dbusObjectPath"), QString() },
            { QStringLiteral("driveObjectPath"), QString() },
            { QStringLiteral("cryptoBackingPath"), QString() },
            { QStringLiteral("isMounted"), true },
            { QStringLiteral("isRemovable"), false },
            { QStringLiteral("isPhone"), false },
            { QStringLiteral("isUsbOrCard"), false },
            { QStringLiteral("isLoop"), isLoop },
            { QStringLiteral("isReadOnly"), isReadOnly },
            { QStringLiteral("ejectable"), false },
            { QStringLiteral("canPowerOff"), false },
            { QStringLiteral("encrypted"), false },
            { QStringLiteral("locked"), false },
            { QStringLiteral("bytesTotal"), total },
            { QStringLiteral("bytesUsed"), used },
            { QStringLiteral("usageRatio"), ratio },
            { QStringLiteral("formattedUsage"), (isLoop || isReadOnly) ? formatBytes(total)
                : t->arg2(QStringLiteral("drive_free_of"), formatBytes(showFree ? avail : used), formatBytes(total)) },
            { QStringLiteral("icon"), (isLoop || isOpticalFs) ? QStringLiteral("album") : QStringLiteral("hard_drive") },
        });
    }
}

void PlacesModel::queryGvfsDrives(QVariantList& outDrives) {
    const auto* t = I18n::instance();
    const QString gvfsRoot = gvfsRootDir();
    QSet<QString> mountedRoots;
    for (const QVariant& v : std::as_const(outDrives)) {
        const QString mp = v.toMap().value(QStringLiteral("mountPoint")).toString();
        if (!mp.isEmpty())
            mountedRoots.insert(mp);
    }

    QStringList mountedNamesLower;
    const QDir gdir(gvfsRoot);
    if (gdir.exists()) {
        const QFileInfoList entries = gdir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo& fi : entries) {
            const QString mp = fi.filePath();
            if (mountedRoots.contains(mp))
                continue;
            const QString raw = fi.fileName();
            const QString lower = raw.toLower();
            const bool isPhone = lower.startsWith(QLatin1String("mtp:")) ||
                                 lower.startsWith(QLatin1String("gphoto2:")) ||
                                 lower.startsWith(QLatin1String("afc:"));
            const QString disp = formatGvfsDisplayName(raw);
            mountedNamesLower.append(disp.toLower());

            qint64 total = 0;
            qint64 avail = 0;
            const QStorageInfo si(mp);
            if (si.isValid() && si.bytesTotal() > 0) {
                total = si.bytesTotal();
                avail = si.bytesAvailable();
            }
            const bool showFreeGvfs = (AppController::instance()->driveSpaceMode() == QLatin1String("free"));
            const qint64 used = std::max<qint64>(0, total - avail);
            const qreal ratio = total > 0 ? static_cast<qreal>(used) / static_cast<qreal>(total) : 0.0;
            const QString usage = total > 0
                ? t->arg2(QStringLiteral("drive_free_of"), formatBytes(showFreeGvfs ? avail : used), formatBytes(total))
                : disp;

            outDrives.append(QVariantMap{
                { QStringLiteral("driveId"), QStringLiteral("gvfs:") + raw },
                { QStringLiteral("autoHidden"), false },
                { QStringLiteral("ejectState"), QString() },
                { QStringLiteral("name"), disp },
                { QStringLiteral("mountPoint"), mp },
                { QStringLiteral("devicePath"), raw },
                { QStringLiteral("dbusObjectPath"), QStringLiteral("gvfs-mp://") + mp },
                { QStringLiteral("driveObjectPath"), QString() },
                { QStringLiteral("cryptoBackingPath"), QString() },
                { QStringLiteral("isMounted"), true },
                { QStringLiteral("isRemovable"), true },
                { QStringLiteral("isPhone"), isPhone },
                { QStringLiteral("isUsbOrCard"), false },
                { QStringLiteral("isLoop"), false },
                { QStringLiteral("isReadOnly"), false },
                { QStringLiteral("ejectable"), false },
                { QStringLiteral("canPowerOff"), false },
                { QStringLiteral("encrypted"), false },
                { QStringLiteral("locked"), false },
                { QStringLiteral("bytesTotal"), total },
                { QStringLiteral("bytesUsed"), used },
                { QStringLiteral("usageRatio"), ratio },
                { QStringLiteral("formattedUsage"), usage },
                { QStringLiteral("icon"), isPhone ? QStringLiteral("smartphone") : QStringLiteral("usb") },
            });
        }
    }

    for (const QVariant& pv : std::as_const(m_gioUnmountedPhones)) {
        const QVariantMap pm = pv.toMap();
        const QString name = pm.value(QStringLiteral("name")).toString();
        if (mountedNamesLower.contains(name.toLower()))
            continue;
        outDrives.append(pm);
    }

    probeGioVolumesAsync();
}

void PlacesModel::probeGioVolumesAsync() {
    if (m_gioProbeRunning)
        return;
    const QString gioBin = QStandardPaths::findExecutable(QStringLiteral("gio"));
    if (gioBin.isEmpty())
        return;

    m_gioProbeRunning = true;
    QPointer<PlacesModel> self(this);
    QThreadPool::globalInstance()->start([self, gioBin]() {
        QProcess proc;
        proc.start(gioBin, { QStringLiteral("mount"), QStringLiteral("-li") });
        QVariantList found;
        if (proc.waitForFinished(700) && proc.exitCode() == 0) {
            const QString text = QString::fromUtf8(proc.readAllStandardOutput());
            const QStringList lines = text.split(QLatin1Char('\n'));
            QString curName;
            QString curActRoot;
            bool inVol = false;
            bool hasMount = false;
            auto flushVol = [&]() {
                if (inVol && !hasMount && !curActRoot.isEmpty()) {
                    const QString lowRoot = curActRoot.toLower();
                    if (lowRoot.startsWith(QLatin1String("mtp://")) ||
                        lowRoot.startsWith(QLatin1String("gphoto2://")) ||
                        lowRoot.startsWith(QLatin1String("afc://"))) {
                        const QString disp = curName.isEmpty() ? formatGvfsDisplayName(curActRoot) : curName;
                        found.append(QVariantMap{
                            { QStringLiteral("driveId"), QStringLiteral("gvfs:") + curActRoot },
                            { QStringLiteral("autoHidden"), false },
                            { QStringLiteral("ejectState"), QString() },
                            { QStringLiteral("name"), disp },
                            { QStringLiteral("mountPoint"), QString() },
                            { QStringLiteral("devicePath"), curActRoot },
                            { QStringLiteral("dbusObjectPath"), QStringLiteral("gvfs-uri://") + curActRoot },
                            { QStringLiteral("driveObjectPath"), QString() },
                            { QStringLiteral("cryptoBackingPath"), QString() },
                            { QStringLiteral("isMounted"), false },
                            { QStringLiteral("isRemovable"), true },
                            { QStringLiteral("isPhone"), true },
                            { QStringLiteral("isUsbOrCard"), false },
                            { QStringLiteral("isLoop"), false },
                            { QStringLiteral("isReadOnly"), false },
                            { QStringLiteral("ejectable"), false },
                            { QStringLiteral("canPowerOff"), false },
                            { QStringLiteral("encrypted"), false },
                            { QStringLiteral("locked"), false },
                            { QStringLiteral("bytesTotal"), qint64(0) },
                            { QStringLiteral("bytesUsed"), qint64(0) },
                            { QStringLiteral("usageRatio"), 0.0 },
                            { QStringLiteral("formattedUsage"), I18n::instance()->tr(QStringLiteral("drive_click_mount_plain")) },
                            { QStringLiteral("icon"), QStringLiteral("smartphone") },
                        });
                    }
                }
                inVol = false;
                hasMount = false;
                curName.clear();
                curActRoot.clear();
            };
            static const QRegularExpression kVolRe(QStringLiteral("^\\s*Volume\\(\\d+\\):\\s*(.+)$"));
            for (const QString& line : lines) {
                const auto m = kVolRe.match(line);
                if (m.hasMatch()) {
                    flushVol();
                    inVol = true;
                    curName = m.captured(1).trimmed();
                } else if (line.startsWith(QLatin1String("Drive(")) || line.startsWith(QLatin1String("Mount("))) {
                    flushVol();
                } else if (inVol) {
                    const QString trimmed = line.trimmed();
                    if (trimmed.startsWith(QLatin1String("Mount(")))
                        hasMount = true;
                    else if (trimmed.startsWith(QLatin1String("activation_root=")))
                        curActRoot = trimmed.mid(16).trimmed();
                }
            }
            flushVol();
        }
        if (!self)
            return;
        QMetaObject::invokeMethod(self, [self, found]() {
            if (!self)
                return;
            self->m_gioProbeRunning = false;
            if (self->m_gioUnmountedPhones != found) {
                self->m_gioUnmountedPhones = found;
                self->refreshDrives();
            }
        }, Qt::QueuedConnection);
    });
}

void PlacesModel::refreshDrives() {
    QVariantList list;
    queryUDisksDrives(list);
    queryGvfsDrives(list);

    if (list.isEmpty()) {
        const auto* t = I18n::instance();
        const bool showFreeFallback = (AppController::instance()->driveSpaceMode() == QLatin1String("free"));
        QSet<QString> seenDevices;
        QList<QStorageInfo> vols = QStorageInfo::mountedVolumes();
        std::sort(vols.begin(), vols.end(), [](const QStorageInfo& a, const QStorageInfo& b) {
            if (a.rootPath() == QLatin1String("/"))
                return true;
            if (b.rootPath() == QLatin1String("/"))
                return false;
            return a.rootPath().size() < b.rootPath().size();
        });
        for (const QStorageInfo& si : vols) {
            if (!si.isValid() || !si.isReady())
                continue;
            const QString mp = si.rootPath();
            const QString canonDev = canonicalDevicePath(QFile::decodeName(si.device()));
            if ((!canonDev.isEmpty() && seenDevices.contains(canonDev)) || isPseudoFs(si.fileSystemType(), mp))
                continue;
            if (!canonDev.isEmpty())
                seenDevices.insert(canonDev);
            QString name = (mp == QLatin1String("/")) ? t->tr(QStringLiteral("drive_system")) : si.name();
            if (name.isEmpty())
                name = QFileInfo(mp).fileName();
            if (name.isEmpty())
                name = mp;
            const qint64 total = si.bytesTotal();
            const qint64 avail = si.bytesAvailable();
            const qint64 used = std::max<qint64>(0, total - avail);
            const QString driveId = !canonDev.isEmpty() ? (QStringLiteral("dev:") + canonDev) : (QStringLiteral("mp:") + mp);
            list.append(QVariantMap{
                { QStringLiteral("driveId"), driveId },
                { QStringLiteral("autoHidden"), isAutoHiddenMountPoint(mp) },
                { QStringLiteral("ejectState"), QString() },
                { QStringLiteral("name"), name },
                { QStringLiteral("mountPoint"), mp },
                { QStringLiteral("devicePath"), QFile::decodeName(si.device()) },
                { QStringLiteral("dbusObjectPath"), QString() },
                { QStringLiteral("driveObjectPath"), QString() },
                { QStringLiteral("cryptoBackingPath"), QString() },
                { QStringLiteral("isMounted"), true },
                { QStringLiteral("isRemovable"), false },
                { QStringLiteral("isPhone"), false },
                { QStringLiteral("isUsbOrCard"), false },
                { QStringLiteral("ejectable"), false },
                { QStringLiteral("canPowerOff"), false },
                { QStringLiteral("encrypted"), false },
                { QStringLiteral("locked"), false },
                { QStringLiteral("bytesTotal"), total },
                { QStringLiteral("bytesUsed"), used },
                { QStringLiteral("usageRatio"), total > 0 ? static_cast<qreal>(used) / static_cast<qreal>(total) : 0.0 },
                { QStringLiteral("formattedUsage"), t->arg2(QStringLiteral("drive_free_of"), formatBytes(showFreeFallback ? avail : used), formatBytes(total)) },
                { QStringLiteral("icon"), QStringLiteral("hard_drive") },
            });
        }
    }

    if (!m_ejectingDrives.isEmpty()) {
        list.erase(std::remove_if(list.begin(), list.end(), [this](const QVariant& v) {
            const QVariantMap m = v.toMap();
            const QString id = m.value(QStringLiteral("driveId")).toString();
            const QString obj = m.value(QStringLiteral("dbusObjectPath")).toString();
            const QString drv = m.value(QStringLiteral("driveObjectPath")).toString();
            const QString cry = m.value(QStringLiteral("cryptoBackingPath")).toString();
            for (const EjectingEntry& e : std::as_const(m_ejectingDrives)) {
                if ((!id.isEmpty() && id == e.driveId) ||
                    (!obj.isEmpty() && e.matchPaths.contains(obj)) ||
                    (!drv.isEmpty() && e.matchPaths.contains(drv)) ||
                    (!cry.isEmpty() && e.matchPaths.contains(cry))) {
                    return true;
                }
            }
            return false;
        }), list.end());

        for (const EjectingEntry& e : std::as_const(m_ejectingDrives)) {
            QVariantMap snap = e.snapshot;
            snap.insert(QStringLiteral("ejectState"), e.state);
            snap.insert(QStringLiteral("autoHidden"), false);
            list.append(snap);
        }
    }

    auto driveTier = [](const QVariantMap& m) -> int {
        if (m.value(QStringLiteral("encrypted")).toBool() || m.value(QStringLiteral("locked")).toBool())
            return 5; // 6) Encrypted devices
        if (m.value(QStringLiteral("mountPoint")).toString() == QLatin1String("/"))
            return 0; // 1) System
        if (m.value(QStringLiteral("isLoop")).toBool()
                || m.value(QStringLiteral("icon")).toString() == QLatin1String("album")) {
            return 4; // 5) Mounted disk images
        }
        if (m.value(QStringLiteral("isPhone")).toBool())
            return 3; // 4) Phones
        if (m.value(QStringLiteral("isUsbOrCard")).toBool() || m.value(QStringLiteral("isRemovable")).toBool())
            return 2; // 3) USB flash drives / SD cards / removable media
        return 1;     // 2) Other internal disks
    };

    std::stable_sort(list.begin(), list.end(), [&driveTier](const QVariant& a, const QVariant& b) {
        const auto ma = a.toMap();
        const auto mb = b.toMap();
        const int ta = driveTier(ma);
        const int tb = driveTier(mb);
        if (ta != tb)
            return ta < tb;
        const bool aMnt = ma.value(QStringLiteral("isMounted")).toBool();
        const bool bMnt = mb.value(QStringLiteral("isMounted")).toBool();
        if (aMnt != bMnt)
            return aMnt;
        return ma.value(QStringLiteral("name")).toString().compare(
                   mb.value(QStringLiteral("name")).toString(), Qt::CaseInsensitive) < 0;
    });

    const auto* app = AppController::instance();
    const QStringList customOrder = app->driveOrder();
    if (!customOrder.isEmpty() && list.size() > 1) {
        QList<int> slotsIdx;
        QList<QVariant> slotItems;
        for (int i = 0; i < list.size(); ++i) {
            const QString id = list.at(i).toMap().value(QStringLiteral("driveId")).toString();
            if (!id.isEmpty() && customOrder.contains(id)) {
                slotsIdx.append(i);
                slotItems.append(list.at(i));
            }
        }
        if (slotItems.size() > 1) {
            std::stable_sort(slotItems.begin(), slotItems.end(), [&customOrder](const QVariant& a, const QVariant& b) {
                const QString ia = a.toMap().value(QStringLiteral("driveId")).toString();
                const QString ib = b.toMap().value(QStringLiteral("driveId")).toString();
                return customOrder.indexOf(ia) < customOrder.indexOf(ib);
            });
            for (int k = 0; k < slotsIdx.size(); ++k)
                list[slotsIdx.at(k)] = slotItems.at(k);
        }
    }

    const QStringList disabledIds = app->disabledDriveIds();
    const QStringList removedIds = app->removedDriveIds();
    const QStringList revealedIds = app->revealedDriveIds();

    QVariantList nextDrives;
    QVariantList nextEditable;
    QVariantList nextAddable;
    for (const QVariant& v : std::as_const(list)) {
        const QVariantMap m = v.toMap();
        const QString id = m.value(QStringLiteral("driveId")).toString();
        const bool isEjecting = !m.value(QStringLiteral("ejectState")).toString().isEmpty();
        const bool autoHidden = m.value(QStringLiteral("autoHidden")).toBool();
        const bool isAddable = !isEjecting && ((autoHidden && !revealedIds.contains(id)) || removedIds.contains(id));
        if (isAddable) {
            const QString mp = m.value(QStringLiteral("mountPoint")).toString();
            const qint64 total = m.value(QStringLiteral("bytesTotal")).toLongLong();
            QString sub = !mp.isEmpty() ? mp : m.value(QStringLiteral("devicePath")).toString();
            if (total > 0)
                sub = sub.isEmpty() ? formatBytes(total) : (sub + QStringLiteral(" · ") + formatBytes(total));
            nextAddable.append(QVariantMap{
                { QStringLiteral("id"), id },
                { QStringLiteral("label"), m.value(QStringLiteral("name")).toString() },
                { QStringLiteral("icon"), m.value(QStringLiteral("icon")).toString() },
                { QStringLiteral("subtitle"), sub },
                { QStringLiteral("isAutoHidden"), autoHidden },
            });
            continue;
        }
        const bool enabled = isEjecting || !disabledIds.contains(id);
        nextEditable.append(QVariantMap{
            { QStringLiteral("id"), id },
            { QStringLiteral("label"), m.value(QStringLiteral("name")).toString() },
            { QStringLiteral("icon"), m.value(QStringLiteral("icon")).toString() },
            { QStringLiteral("enabled"), enabled },
            { QStringLiteral("isAutoHidden"), autoHidden },
        });
        if (enabled)
            nextDrives.append(m);
    }

    if (nextDrives == m_drives && nextEditable == m_editableDrives && nextAddable == m_addableDrives)
        return;

    m_drives = std::move(nextDrives);
    m_editableDrives = std::move(nextEditable);
    m_addableDrives = std::move(nextAddable);
    emit drivesChanged();
}

void PlacesModel::mountDrive(const QString& dbusObjectPath) {
    if (dbusObjectPath.isEmpty())
        return;
    m_lastDriveAction = QStringLiteral("mount");
    m_lastDriveObj = dbusObjectPath;
    if (dbusObjectPath.startsWith(QLatin1String("gvfs-uri://"))) {
        const QString uri = dbusObjectPath.mid(11);
        const QString gioBin = QStandardPaths::findExecutable(QStringLiteral("gio"));
        if (gioBin.isEmpty())
            return;
        auto* proc = new QProcess(this);
        connect(proc, &QProcess::finished, this, [this, proc, uri](int exitCode, QProcess::ExitStatus) {
            proc->deleteLater();
            if (exitCode != 0) {
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                if (!isUserCancelledAuthError(QString(), err))
                    emit driveError(err.isEmpty() ? I18n::instance()->tr(QStringLiteral("toast_drive_error")) : err);
                return;
            }
            m_gioUnmountedPhones.clear();
            refreshDrives();
            for (const QVariant& v : std::as_const(m_drives)) {
                const QVariantMap m = v.toMap();
                const QString mp = m.value(QStringLiteral("mountPoint")).toString();
                if (m.value(QStringLiteral("isMounted")).toBool() && mp.startsWith(gvfsRootDir())) {
                    emit toastMessage(I18n::instance()->arg1(QStringLiteral("toast_drive_mounted"),
                        m.value(QStringLiteral("name")).toString()));
                    emit driveMounted(mp);
                    break;
                }
            }
        });
        proc->start(gioBin, { QStringLiteral("mount"), uri });
        return;
    }
    QString label;
    for (const QVariant& v : std::as_const(m_drives)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("dbusObjectPath")).toString() == dbusObjectPath) {
            label = m.value(QStringLiteral("name")).toString();
            break;
        }
    }
    auto bus = QDBusConnection::systemBus();
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), dbusObjectPath,
        QStringLiteral("org.freedesktop.UDisks2.Filesystem"), QStringLiteral("Mount"));
    msg << QVariantMap{};

    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, label]() {
        watcher->deleteLater();
        QDBusPendingReply<QString> reply = *watcher;
        if (reply.isError()) {
            if (!isUserCancelledAuthError(reply.error().name(), reply.error().message()))
                emit driveError(reply.error().message());
            return;
        }
        const QString mp = reply.value();
        refreshDrives();
        const QString disp = !label.isEmpty() ? label : QFileInfo(mp).fileName();
        emit toastMessage(I18n::instance()->arg1(QStringLiteral("toast_drive_mounted"), disp));
        emit driveMounted(mp);
    });
}

void PlacesModel::unmountDrive(const QString& dbusObjectPath) {
    if (dbusObjectPath.isEmpty())
        return;
    m_lastDriveAction = QStringLiteral("unmount");
    m_lastDriveObj = dbusObjectPath;
    if (dbusObjectPath.startsWith(QLatin1String("gvfs-mp://"))) {
        const QString mp = dbusObjectPath.mid(10);
        const QString gioBin = QStandardPaths::findExecutable(QStringLiteral("gio"));
        if (gioBin.isEmpty())
            return;
        auto* proc = new QProcess(this);
        connect(proc, &QProcess::finished, this, [this, proc](int exitCode, QProcess::ExitStatus) {
            proc->deleteLater();
            if (exitCode != 0) {
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                if (!isUserCancelledAuthError(QString(), err))
                    emit driveError(err.isEmpty() ? I18n::instance()->tr(QStringLiteral("toast_drive_error")) : err);
                return;
            }
            refreshDrives();
            emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_drive_unmounted")));
        });
        proc->start(gioBin, { QStringLiteral("mount"), QStringLiteral("-u"), mp });
        return;
    }
    static const QRegularExpression kLoopObjRe(QStringLiteral(R"(^(/org/freedesktop/UDisks2/block_devices/loop\d+)(?:p\d+)?$)"));
    const QString loopObjPath = kLoopObjRe.match(dbusObjectPath).captured(1);

    auto bus = QDBusConnection::systemBus();
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), dbusObjectPath,
        QStringLiteral("org.freedesktop.UDisks2.Filesystem"), QStringLiteral("Unmount"));
    msg << QVariantMap{};

    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, loopObjPath]() {
        watcher->deleteLater();
        QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            if (!isUserCancelledAuthError(reply.error().name(), reply.error().message()))
                emit driveError(reply.error().message());
            return;
        }
        refreshDrives();
        if (!loopObjPath.isEmpty()) {
            auto loopBus = QDBusConnection::systemBus();
            QDBusMessage delMsg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), loopObjPath,
                QStringLiteral("org.freedesktop.UDisks2.Loop"), QStringLiteral("Delete"));
            delMsg << QVariantMap{};
            auto* delWatcher = new QDBusPendingCallWatcher(loopBus.asyncCall(delMsg), this);
            connect(delWatcher, &QDBusPendingCallWatcher::finished, this, [this, delWatcher]() {
                delWatcher->deleteLater();
                refreshDrives();
            });
        }
        emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_drive_unmounted")));
    });
}

void PlacesModel::ejectDrive(const QString& dbusObjectPath) {
    if (!dbusObjectPath.isEmpty()) {
        m_lastDriveAction = QStringLiteral("eject");
        m_lastDriveObj = dbusObjectPath;
    }
    safelyRemoveDrive(dbusObjectPath);
}

bool PlacesModel::hasRetryableDriveAction() const {
    return !m_lastDriveAction.isEmpty() && !m_lastDriveObj.isEmpty();
}

void PlacesModel::retryLastDriveAction() {
    if (!hasRetryableDriveAction())
        return;
    const QString action = m_lastDriveAction;
    const QString obj = m_lastDriveObj;
    if (action == QLatin1String("mount"))
        mountDrive(obj);
    else if (action == QLatin1String("unmount"))
        unmountDrive(obj);
    else if (action == QLatin1String("eject"))
        ejectDrive(obj);
}

void PlacesModel::unlockEncryptedDrive(const QString& dbusObjectPath, const QString& passphrase) {
    if (dbusObjectPath.isEmpty())
        return;
    auto bus = QDBusConnection::systemBus();
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), dbusObjectPath,
        QStringLiteral("org.freedesktop.UDisks2.Encrypted"), QStringLiteral("Unlock"));
    msg << passphrase << QVariantMap{};

    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher]() {
        watcher->deleteLater();
        QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            if (!isUserCancelledAuthError(reply.error().name(), reply.error().message()))
                emit driveError(reply.error().message());
            return;
        }
        const QString unlockedObj = reply.value().path();
        refreshDrives();
        emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_drive_unlocked")));
        if (!unlockedObj.isEmpty() && unlockedObj != QLatin1String("/"))
            mountDrive(unlockedObj);
    });
}

void PlacesModel::safelyRemoveDrive(const QString& dbusObjectPath) {
    if (dbusObjectPath.isEmpty())
        return;
    if (dbusObjectPath.startsWith(QLatin1String("gvfs-mp://")) ||
        dbusObjectPath.startsWith(QLatin1String("gvfs-uri://"))) {
        QList<EjectingEntry> added;
        for (const QVariant& v : std::as_const(m_drives)) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("dbusObjectPath")).toString() == dbusObjectPath) {
                EjectingEntry entry;
                entry.driveId = m.value(QStringLiteral("driveId")).toString();
                entry.matchPaths = { dbusObjectPath };
                entry.snapshot = m;
                entry.state = QStringLiteral("ejecting");
                added.append(entry);
            }
        }
        for (const EjectingEntry& e : std::as_const(added))
            m_ejectingDrives.append(e);
        if (!added.isEmpty())
            refreshDrives();

        const QString target = dbusObjectPath.startsWith(QLatin1String("gvfs-mp://"))
            ? dbusObjectPath.mid(10) : dbusObjectPath.mid(11);
        const QString gioBin = QStandardPaths::findExecutable(QStringLiteral("gio"));
        if (gioBin.isEmpty()) {
            m_ejectingDrives.erase(std::remove_if(m_ejectingDrives.begin(), m_ejectingDrives.end(),
                [&dbusObjectPath](const EjectingEntry& e) { return e.matchPaths.contains(dbusObjectPath); }),
                m_ejectingDrives.end());
            refreshDrives();
            return;
        }
        auto* proc = new QProcess(this);
        connect(proc, &QProcess::finished, this, [this, proc, dbusObjectPath](int exitCode, QProcess::ExitStatus) {
            proc->deleteLater();
            if (exitCode != 0) {
                m_ejectingDrives.erase(std::remove_if(m_ejectingDrives.begin(), m_ejectingDrives.end(),
                    [&dbusObjectPath](const EjectingEntry& e) { return e.matchPaths.contains(dbusObjectPath); }),
                    m_ejectingDrives.end());
                refreshDrives();
                const QString err = QString::fromUtf8(proc->readAllStandardError()).trimmed();
                if (!isUserCancelledAuthError(QString(), err))
                    emit driveError(err.isEmpty() ? I18n::instance()->tr(QStringLiteral("toast_drive_error")) : err);
                return;
            }
            for (EjectingEntry& e : m_ejectingDrives) {
                if (e.matchPaths.contains(dbusObjectPath))
                    e.state = QStringLiteral("ejected");
            }
            refreshDrives();
            emit toastMessage(I18n::instance()->tr(QStringLiteral("toast_drive_unmounted")));
            QPointer<PlacesModel> self(this);
            QTimer::singleShot(1100, this, [self, dbusObjectPath]() {
                if (!self)
                    return;
                self->m_ejectingDrives.erase(std::remove_if(self->m_ejectingDrives.begin(), self->m_ejectingDrives.end(),
                    [&dbusObjectPath](const EjectingEntry& e) { return e.matchPaths.contains(dbusObjectPath); }),
                    self->m_ejectingDrives.end());
                self->refreshDrives();
            });
        });
        proc->start(gioBin, { QStringLiteral("mount"), QStringLiteral("-u"), target });
        return;
    }

    struct RemovePlan {
        QString driveObj;
        bool ejectable = false;
        bool canPowerOff = false;
        QStringList mountedFsPaths;
        QStringList cryptoLockPaths;
        QStringList suppressedPaths;
        QStringList ejectingDriveIds;
    };
    auto plan = std::make_shared<RemovePlan>();
    plan->driveObj = dbusObjectPath;
    plan->suppressedPaths.append(dbusObjectPath);

    for (const QVariant& v : std::as_const(m_drives)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("dbusObjectPath")).toString() == dbusObjectPath ||
            m.value(QStringLiteral("driveObjectPath")).toString() == dbusObjectPath) {
            const QString drv = m.value(QStringLiteral("driveObjectPath")).toString();
            if (!drv.isEmpty()) {
                plan->driveObj = drv;
                plan->suppressedPaths.append(drv);
            }
            plan->ejectable = m.value(QStringLiteral("ejectable")).toBool();
            plan->canPowerOff = m.value(QStringLiteral("canPowerOff")).toBool();
            break;
        }
    }

    for (const QVariant& v : std::as_const(m_drives)) {
        const QVariantMap m = v.toMap();
        const QString obj = m.value(QStringLiteral("dbusObjectPath")).toString();
        const QString drv = m.value(QStringLiteral("driveObjectPath")).toString();
        const bool sameDrive = (!plan->driveObj.isEmpty() && drv == plan->driveObj) || (obj == dbusObjectPath);
        if (!sameDrive)
            continue;
        if (!obj.isEmpty() && !plan->suppressedPaths.contains(obj))
            plan->suppressedPaths.append(obj);
        if (m.value(QStringLiteral("isMounted")).toBool() && !obj.isEmpty())
            plan->mountedFsPaths.append(obj);
        const QString backing = m.value(QStringLiteral("cryptoBackingPath")).toString();
        if (!backing.isEmpty() && !m.value(QStringLiteral("locked")).toBool() && !plan->cryptoLockPaths.contains(backing)) {
            plan->cryptoLockPaths.append(backing);
            if (!plan->suppressedPaths.contains(backing))
                plan->suppressedPaths.append(backing);
        }

        const QString id = m.value(QStringLiteral("driveId")).toString();
        if (!id.isEmpty())
            plan->ejectingDriveIds.append(id);
        EjectingEntry entry;
        entry.driveId = id;
        if (!obj.isEmpty()) entry.matchPaths.append(obj);
        if (!drv.isEmpty()) entry.matchPaths.append(drv);
        if (!backing.isEmpty()) entry.matchPaths.append(backing);
        entry.snapshot = m;
        entry.state = QStringLiteral("ejecting");
        m_ejectingDrives.append(entry);
    }

    refreshDrives();

    auto matchesPlan = [plan](const EjectingEntry& e) {
        if (!e.driveId.isEmpty() && plan->ejectingDriveIds.contains(e.driveId))
            return true;
        for (const QString& p : std::as_const(plan->suppressedPaths)) {
            if (!p.isEmpty() && e.matchPaths.contains(p))
                return true;
        }
        return false;
    };

    auto clearSuppressed = [this, matchesPlan]() {
        m_ejectingDrives.erase(std::remove_if(m_ejectingDrives.begin(), m_ejectingDrives.end(), matchesPlan),
            m_ejectingDrives.end());
    };

    auto markEjectedAndClearLater = [this, matchesPlan, clearSuppressed](const QString& toastMsg) {
        for (EjectingEntry& e : m_ejectingDrives) {
            if (matchesPlan(e))
                e.state = QStringLiteral("ejected");
        }
        refreshDrives();
        if (!toastMsg.isEmpty())
            emit toastMessage(toastMsg);
        QPointer<PlacesModel> self(this);
        QTimer::singleShot(1100, this, [self, clearSuppressed]() {
            if (!self)
                return;
            clearSuppressed();
            self->refreshDrives();
        });
    };

    auto runStep = std::make_shared<std::function<void()>>();
    *runStep = [this, plan, runStep, clearSuppressed, markEjectedAndClearLater]() {
        auto bus = QDBusConnection::systemBus();
        if (!plan->mountedFsPaths.isEmpty()) {
            const QString fsObj = plan->mountedFsPaths.takeFirst();
            QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), fsObj,
                QStringLiteral("org.freedesktop.UDisks2.Filesystem"), QStringLiteral("Unmount"));
            msg << QVariantMap{};
            auto* w = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, runStep, clearSuppressed](QDBusPendingCallWatcher*) {
                w->deleteLater();
                QDBusPendingReply<> reply = *w;
                if (reply.isError() &&
                    !reply.error().name().contains(QLatin1String("NotMounted"), Qt::CaseInsensitive)) {
                    clearSuppressed();
                    refreshDrives();
                    if (!isUserCancelledAuthError(reply.error().name(), reply.error().message()))
                        emit driveError(reply.error().message());
                    return;
                }
                (*runStep)();
            });
            return;
        }

        if (!plan->cryptoLockPaths.isEmpty()) {
            const QString cryptObj = plan->cryptoLockPaths.takeFirst();
            QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), cryptObj,
                QStringLiteral("org.freedesktop.UDisks2.Encrypted"), QStringLiteral("Lock"));
            msg << QVariantMap{};
            auto* w = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, runStep, clearSuppressed](QDBusPendingCallWatcher*) {
                w->deleteLater();
                QDBusPendingReply<> reply = *w;
                if (reply.isError()) {
                    clearSuppressed();
                    refreshDrives();
                    if (!isUserCancelledAuthError(reply.error().name(), reply.error().message()))
                        emit driveError(reply.error().message());
                    return;
                }
                (*runStep)();
            });
            return;
        }

        const QString method = plan->ejectable
            ? QStringLiteral("Eject")
            : (plan->canPowerOff ? QStringLiteral("PowerOff") : QString());
        if (!method.isEmpty() && plan->driveObj.startsWith(QLatin1String("/org/freedesktop/UDisks2/drives/"))) {
            QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), plan->driveObj,
                QStringLiteral("org.freedesktop.UDisks2.Drive"), method);
            msg << QVariantMap{};
            auto* w = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, clearSuppressed, markEjectedAndClearLater](QDBusPendingCallWatcher*) {
                w->deleteLater();
                QDBusPendingReply<> reply = *w;
                if (reply.isError()) {
                    clearSuppressed();
                    refreshDrives();
                    if (!isUserCancelledAuthError(reply.error().name(), reply.error().message()))
                        emit driveError(reply.error().message());
                    return;
                }
                markEjectedAndClearLater(I18n::instance()->tr(QStringLiteral("toast_drive_ejected")));
            });
            return;
        }

        markEjectedAndClearLater(I18n::instance()->tr(QStringLiteral("toast_drive_unmounted")));
    };
    (*runStep)();
}

void PlacesModel::setFileOpsManager(FileOpsManager* ops) {
    m_fileOps = ops;
}

void PlacesModel::formatDrive(const QString& dbusObjectPath, const QString& fsType,
    const QString& label, bool fullErase) {
    if (dbusObjectPath.isEmpty() || dbusObjectPath.startsWith(QLatin1String("gvfs-"))) {
        emit formatFinished(false, I18n::instance()->tr(QStringLiteral("toast_format_unsupported")));
        return;
    }

    bool isMounted = false;
    bool allowed = false;
    QString driveName;
    for (const QVariant& v : std::as_const(m_drives)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("dbusObjectPath")).toString() == dbusObjectPath) {
            isMounted = m.value(QStringLiteral("isMounted")).toBool();
            allowed = m.value(QStringLiteral("isUsbOrCard")).toBool();
            driveName = m.value(QStringLiteral("name")).toString();
            break;
        }
    }
    if (!allowed) {
        emit formatFinished(false, I18n::instance()->tr(QStringLiteral("toast_format_unsupported")));
        return;
    }

    const QString normFs = fsType.trimmed().toLower();
    if (normFs != QLatin1String("vfat") && normFs != QLatin1String("exfat") &&
        normFs != QLatin1String("ext4") && normFs != QLatin1String("ntfs")) {
        emit formatFinished(false, I18n::instance()->tr(QStringLiteral("toast_format_unsupported")));
        return;
    }

    if (m_formatJobId > 0 && m_fileOps)
        m_fileOps->finishExternalJob(m_formatJobId, true);

    m_formatTargetObj = dbusObjectPath;
    m_formatTargetFs = normFs;
    m_formatUdisksJobPath.clear();
    m_formatOp.clear();
    m_formatProgress = 0.0;
    m_formatProgressValid = false;
    m_formatRate = 0;
    m_formatCancelRequested = false;

    const QString titleLabel = !driveName.isEmpty() ? driveName : QFileInfo(dbusObjectPath).fileName();
    const int fmtJobId = m_fileOps
        ? m_fileOps->beginExternalJob(
              I18n::instance()->arg1(QStringLiteral("job_formatting"), titleLabel),
              normFs.toUpper(),
              true,
              [this]() {
                  m_formatCancelRequested = true;
                  if (!m_formatUdisksJobPath.isEmpty()) {
                      auto bus = QDBusConnection::systemBus();
                      QDBusMessage cancelMsg = QDBusMessage::createMethodCall(
                          QStringLiteral("org.freedesktop.UDisks2"), m_formatUdisksJobPath,
                          QStringLiteral("org.freedesktop.UDisks2.Job"), QStringLiteral("Cancel"));
                      cancelMsg << QVariantMap{};
                      bus.asyncCall(cancelMsg);
                  }
              })
        : -1;
    m_formatJobId = fmtJobId;

    auto finishFmtJob = [this, fmtJobId](bool cancelled) {
        if (fmtJobId > 0 && m_fileOps)
            m_fileOps->finishExternalJob(fmtJobId, cancelled);
        if (m_formatJobId == fmtJobId) {
            m_formatJobId = -1;
            m_formatTargetObj.clear();
            m_formatTargetFs.clear();
            m_formatUdisksJobPath.clear();
            m_formatOp.clear();
            m_formatProgress = 0.0;
            m_formatProgressValid = false;
            m_formatRate = 0;
            m_formatCancelRequested = false;
        }
    };

    QString driveObjPath;
    QString wholeDiskObjPath = dbusObjectPath;
    quint64 wholeDiskSize = 0;
    QStringList mountedChildren;
    bool needsRepartition = false;

    {
        auto bus = QDBusConnection::systemBus();
        if (bus.isConnected()) {
            QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
                QStringLiteral("/org/freedesktop/UDisks2"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                QStringLiteral("GetManagedObjects"));
            QDBusMessage reply = bus.call(call, QDBus::Block, 800);
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                const auto objects = qdbus_cast<UDisksObjectMap>(reply.arguments().at(0));
                const QDBusObjectPath targetObj(dbusObjectPath);
                if (objects.contains(targetObj)) {
                    const UDisksInterfaceMap& targetIfaces = objects.value(targetObj);
                    const QVariantMap blk = targetIfaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"));
                    driveObjPath = blk.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
                    const QByteArray fsType = blk.value(QStringLiteral("IdType")).toByteArray();
                    const bool isOpticalFs = (fsType.compare("iso9660", Qt::CaseInsensitive) == 0
                        || fsType.compare("udf", Qt::CaseInsensitive) == 0);

                    if (targetIfaces.contains(QStringLiteral("org.freedesktop.UDisks2.Partition"))) {
                        const QVariantMap part = targetIfaces.value(QStringLiteral("org.freedesktop.UDisks2.Partition"));
                        const QString tbl = part.value(QStringLiteral("Table")).value<QDBusObjectPath>().path();
                        if (!tbl.isEmpty() && tbl != QLatin1String("/"))
                            wholeDiskObjPath = tbl;
                        if (part.value(QStringLiteral("Offset")).toULongLong() == 0ULL)
                            needsRepartition = true;
                    }
                    if (targetIfaces.contains(QStringLiteral("org.freedesktop.UDisks2.PartitionTable")) || isOpticalFs)
                        needsRepartition = true;

                    const QDBusObjectPath wholeObj(wholeDiskObjPath);
                    if (objects.contains(wholeObj)) {
                        wholeDiskSize = objects.value(wholeObj)
                            .value(QStringLiteral("org.freedesktop.UDisks2.Block"))
                            .value(QStringLiteral("Size")).toULongLong();
                    }
                }

                for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
                    const UDisksInterfaceMap& ifaces = it.value();
                    if (!ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Filesystem")) ||
                        !ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Block"))) {
                        continue;
                    }
                    const QString objPath = it.key().path();
                    const QString blkDrive = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"))
                        .value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
                    const bool sameDrive = !driveObjPath.isEmpty() && driveObjPath != QLatin1String("/")
                        && blkDrive == driveObjPath;
                    if (objPath != dbusObjectPath && objPath != wholeDiskObjPath && !sameDrive)
                        continue;
                    const QByteArrayList mps = qdbus_cast<QByteArrayList>(
                        ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Filesystem")).value(QStringLiteral("MountPoints")));
                    if (!mps.isEmpty())
                        mountedChildren.append(objPath);
                }
            }
        }
    }
    if (isMounted && !mountedChildren.contains(dbusObjectPath))
        mountedChildren.prepend(dbusObjectPath);

    QVariantMap fmtOpts;
    QString cleanLabel = label.trimmed();
    if (normFs == QLatin1String("vfat"))
        cleanLabel = sanitizeVfatLabel(cleanLabel);
    if (!cleanLabel.isEmpty())
        fmtOpts.insert(QStringLiteral("label"), cleanLabel);
    fmtOpts.insert(QStringLiteral("update-partition-type"), true);
    if (normFs == QLatin1String("ext4"))
        fmtOpts.insert(QStringLiteral("take-ownership"), true);

    auto doRepartitionAndFormat = std::make_shared<std::function<void()>>();
    *doRepartitionAndFormat = [this, wholeDiskObjPath, wholeDiskSize, normFs, fmtOpts, fullErase, finishFmtJob]() {
        m_formatTargetObj = wholeDiskObjPath;
        auto bus = QDBusConnection::systemBus();
        const QString tableType = (wholeDiskSize > (2ULL * 1024ULL * 1024ULL * 1024ULL * 1024ULL))
            ? QStringLiteral("gpt")
            : QStringLiteral("dos");

        QVariantMap tableOpts;
        tableOpts.insert(QStringLiteral("tear-down"), true);
        if (fullErase)
            tableOpts.insert(QStringLiteral("erase"), QStringLiteral("zero"));

        QDBusMessage tblMsg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), wholeDiskObjPath,
            QStringLiteral("org.freedesktop.UDisks2.Block"), QStringLiteral("Format"));
        tblMsg << tableType << tableOpts;
        auto* wTbl = new QDBusPendingCallWatcher(bus.asyncCall(tblMsg, fullErase ? 3600000 : 300000), this);
        connect(wTbl, &QDBusPendingCallWatcher::finished, this,
            [this, wTbl, wholeDiskObjPath, normFs, fmtOpts, finishFmtJob](QDBusPendingCallWatcher*) {
                wTbl->deleteLater();
                QDBusPendingReply<> tblReply = *wTbl;
                const bool cancelled = m_formatCancelRequested;
                if (tblReply.isError()) {
                    finishFmtJob(true);
                    refreshDrives();
                    if (cancelled || isUserCancelledAuthError(tblReply.error().name(), tblReply.error().message())) {
                        emit formatFinished(false, QString());
                        return;
                    }
                    const QString err = tblReply.error().message();
                    emit formatFinished(false, err);
                    emit driveError(err);
                    return;
                }
                if (cancelled) {
                    finishFmtJob(true);
                    refreshDrives();
                    emit formatFinished(false, QString());
                    return;
                }

                QPointer<PlacesModel> self(this);
                QTimer::singleShot(250, this, [self, wholeDiskObjPath, normFs, fmtOpts, finishFmtJob]() {
                    if (!self)
                        return;
                    auto bus2 = QDBusConnection::systemBus();
                    QDBusMessage partMsg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
                        wholeDiskObjPath, QStringLiteral("org.freedesktop.UDisks2.PartitionTable"),
                        QStringLiteral("CreatePartitionAndFormat"));
                    partMsg << quint64(1048576) << quint64(0) << QString() << QString()
                            << QVariantMap{} << normFs << fmtOpts;
                    auto* wPart = new QDBusPendingCallWatcher(bus2.asyncCall(partMsg, 300000), self);
                    connect(wPart, &QDBusPendingCallWatcher::finished, self,
                        [self, wPart, finishFmtJob](QDBusPendingCallWatcher*) {
                            wPart->deleteLater();
                            if (!self)
                                return;
                            QDBusPendingReply<QDBusObjectPath> pReply = *wPart;
                            const bool c = self->m_formatCancelRequested;
                            finishFmtJob(c || pReply.isError());
                            self->refreshDrives();
                            if (pReply.isError()) {
                                if (c || isUserCancelledAuthError(pReply.error().name(), pReply.error().message())) {
                                    emit self->formatFinished(false, QString());
                                    return;
                                }
                                const QString err = pReply.error().message();
                                emit self->formatFinished(false, err);
                                emit self->driveError(err);
                                return;
                            }
                            const QString okMsg = I18n::instance()->tr(QStringLiteral("toast_format_done"));
                            emit self->formatFinished(true, okMsg);
                            emit self->toastMessage(okMsg);
                        });
                });
            });
    };

    auto doDirectFormat = [this, dbusObjectPath, wholeDiskObjPath, normFs, fmtOpts, fullErase,
                              finishFmtJob, doRepartitionAndFormat]() {
        auto bus = QDBusConnection::systemBus();
        QVariantMap directOpts = fmtOpts;
        if (fullErase)
            directOpts.insert(QStringLiteral("erase"), QStringLiteral("zero"));

        QDBusMessage fmtMsg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), dbusObjectPath,
            QStringLiteral("org.freedesktop.UDisks2.Block"), QStringLiteral("Format"));
        fmtMsg << normFs << directOpts;
        auto* w = new QDBusPendingCallWatcher(bus.asyncCall(fmtMsg, fullErase ? 3600000 : 300000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this,
            [this, w, wholeDiskObjPath, finishFmtJob, doRepartitionAndFormat](QDBusPendingCallWatcher*) {
                w->deleteLater();
                QDBusPendingReply<> reply = *w;
                const bool cancelled = m_formatCancelRequested;
                if (reply.isError()) {
                    const QString err = reply.error().message();
                    if (!cancelled && !wholeDiskObjPath.isEmpty() &&
                        (err.contains(QLatin1String("partition table"), Qt::CaseInsensitive) ||
                         err.contains(QLatin1String("reinitialize"), Qt::CaseInsensitive))) {
                        (*doRepartitionAndFormat)();
                        return;
                    }
                    finishFmtJob(true);
                    refreshDrives();
                    if (cancelled || isUserCancelledAuthError(reply.error().name(), err)) {
                        emit formatFinished(false, QString());
                        return;
                    }
                    emit formatFinished(false, err);
                    emit driveError(err);
                    return;
                }
                finishFmtJob(cancelled);
                refreshDrives();
                const QString okMsg = I18n::instance()->tr(QStringLiteral("toast_format_done"));
                emit formatFinished(true, okMsg);
                emit toastMessage(okMsg);
            });
    };

    auto runFormat = [needsRepartition, doRepartitionAndFormat, doDirectFormat]() {
        if (needsRepartition)
            (*doRepartitionAndFormat)();
        else
            doDirectFormat();
    };

    if (mountedChildren.isEmpty()) {
        runFormat();
        return;
    }

    auto remaining = std::make_shared<QStringList>(mountedChildren);
    auto unmountNext = std::make_shared<std::function<void()>>();
    *unmountNext = [this, remaining, unmountNext, runFormat, finishFmtJob]() mutable {
        if (remaining->isEmpty()) {
            runFormat();
            return;
        }
        const QString obj = remaining->takeFirst();
        auto bus = QDBusConnection::systemBus();
        QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), obj,
            QStringLiteral("org.freedesktop.UDisks2.Filesystem"), QStringLiteral("Unmount"));
        msg << QVariantMap{};
        auto* w = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, unmountNext, finishFmtJob](QDBusPendingCallWatcher*) {
            w->deleteLater();
            QDBusPendingReply<> reply = *w;
            if (reply.isError() &&
                !reply.error().name().contains(QLatin1String("NotMounted"), Qt::CaseInsensitive)) {
                const QString err = reply.error().message();
                finishFmtJob(true);
                refreshDrives();
                if (isUserCancelledAuthError(reply.error().name(), err)) {
                    emit formatFinished(false, QString());
                } else {
                    emit formatFinished(false, err);
                    emit driveError(err);
                }
                return;
            }
            (*unmountNext)();
        });
    };
    (*unmountNext)();
}

QVariantList PlacesModel::removableWriteTargets() const {
    QVariantList out;
    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return out;

    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
        QStringLiteral("/org/freedesktop/UDisks2"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
        QStringLiteral("GetManagedObjects"));
    QDBusMessage reply = bus.call(call, QDBus::Block, 800);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
        return out;

    const auto objects = qdbus_cast<UDisksObjectMap>(reply.arguments().at(0));

    struct DrvInfo {
        QString label;
        bool removable = false;
        bool optical = false;
    };
    QHash<QString, DrvInfo> drives;
    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const UDisksInterfaceMap& ifaces = it.value();
        if (!ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Drive")))
            continue;
        const QVariantMap drv = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Drive"));
        const QString busType = drv.value(QStringLiteral("ConnectionBus")).toString().toLower();
        const bool isRemovable = drv.value(QStringLiteral("Removable")).toBool() ||
                                 drv.value(QStringLiteral("MediaRemovable")).toBool() ||
                                 busType == QLatin1String("usb") ||
                                 busType == QLatin1String("sdio") ||
                                 busType == QLatin1String("mmc");
        const QString media = drv.value(QStringLiteral("Media")).toString().toLower();
        const bool isOptical = drv.value(QStringLiteral("Optical")).toBool() || media.contains(QLatin1String("optical"));
        const QString vendorModel = (drv.value(QStringLiteral("Vendor")).toString() + QLatin1Char(' ') +
                                     drv.value(QStringLiteral("Model")).toString()).simplified();
        drives.insert(it.key().path(), DrvInfo{ vendorModel, isRemovable, isOptical });
    }

    for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
        const UDisksInterfaceMap& ifaces = it.value();
        if (!ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Block")) ||
            ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Partition")) ||
            ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Loop"))) {
            continue;
        }
        const QVariantMap block = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"));
        if (block.value(QStringLiteral("ReadOnly")).toBool())
            continue;
        const quint64 sizeBytes = block.value(QStringLiteral("Size")).toULongLong();
        if (sizeBytes == 0)
            continue;
        const QString driveObj = block.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
        if (driveObj.isEmpty() || driveObj == QLatin1String("/") || !drives.contains(driveObj))
            continue;
        const DrvInfo di = drives.value(driveObj);
        if (!di.removable || di.optical)
            continue;

        QString devPath = QFile::decodeName(block.value(QStringLiteral("Device")).toByteArray());
        while (devPath.endsWith(QLatin1Char('\0')))
            devPath.chop(1);
        if (devPath.isEmpty() || devPath.startsWith(QLatin1String("/dev/loop")) || devPath.startsWith(QLatin1String("/dev/sr")))
            continue;

        const QString name = di.label.isEmpty() ? devPath : QStringLiteral("%1 (%2)").arg(di.label, devPath);
        out.append(QVariantMap{
            { QStringLiteral("blockObjPath"), it.key().path() },
            { QStringLiteral("driveObjPath"), driveObj },
            { QStringLiteral("devicePath"), devPath },
            { QStringLiteral("name"), name },
            { QStringLiteral("sizeBytes"), static_cast<qint64>(sizeBytes) },
            { QStringLiteral("formattedSize"), formatBytes(static_cast<qint64>(sizeBytes)) },
        });
    }
    return out;
}

void PlacesModel::cancelImageWrite() {
    if (m_writeCancelFlag)
        m_writeCancelFlag->store(true);
}

void PlacesModel::writeImageToDrive(const QString& imagePath, const QString& blockObjectPath,
    const QString& driveName) {
    if (m_imageWriteActive || imagePath.isEmpty() || blockObjectPath.isEmpty())
        return;

    const QFileInfo imgInfo(imagePath);
    if (!imgInfo.exists() || !imgInfo.isFile() || imgInfo.size() <= 0) {
        const QString err = I18n::instance()->tr(QStringLiteral("toast_write_img_failed"));
        emit imageWriteFinished(false, err);
        emit driveError(err);
        return;
    }

    auto bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        const QString err = I18n::instance()->tr(QStringLiteral("toast_write_img_failed"));
        emit imageWriteFinished(false, err);
        emit driveError(err);
        return;
    }

    // Find target drive & block capacity + mounted filesystems to unmount first
    QString driveObjPath;
    quint64 blockSize = 0;
    QStringList mountedChildren;
    {
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
            QStringLiteral("/org/freedesktop/UDisks2"), QStringLiteral("org.freedesktop.DBus.ObjectManager"),
            QStringLiteral("GetManagedObjects"));
        QDBusMessage reply = bus.call(call, QDBus::Block, 800);
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            const auto objects = qdbus_cast<UDisksObjectMap>(reply.arguments().at(0));
            const QDBusObjectPath targetObj(blockObjectPath);
            if (objects.contains(targetObj)) {
                const QVariantMap blk = objects.value(targetObj).value(QStringLiteral("org.freedesktop.UDisks2.Block"));
                driveObjPath = blk.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
                blockSize = blk.value(QStringLiteral("Size")).toULongLong();
            }
            for (auto it = objects.constBegin(); it != objects.constEnd(); ++it) {
                const UDisksInterfaceMap& ifaces = it.value();
                if (!ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Filesystem")) ||
                    !ifaces.contains(QStringLiteral("org.freedesktop.UDisks2.Block"))) {
                    continue;
                }
                const QString objPath = it.key().path();
                const QString blkDrive = ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Block"))
                    .value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
                if (objPath != blockObjectPath && (driveObjPath.isEmpty() || blkDrive != driveObjPath))
                    continue;
                const QByteArrayList mps = qdbus_cast<QByteArrayList>(
                    ifaces.value(QStringLiteral("org.freedesktop.UDisks2.Filesystem")).value(QStringLiteral("MountPoints")));
                if (!mps.isEmpty())
                    mountedChildren.append(objPath);
            }
        }
    }

    const qint64 imgBytes = imgInfo.size();
    if (blockSize > 0 && static_cast<quint64>(imgBytes) > blockSize) {
        const QString err = I18n::instance()->tr(QStringLiteral("toast_write_img_too_large"));
        emit imageWriteFinished(false, err);
        emit driveError(err);
        return;
    }

    const QString targetLabel = !driveName.isEmpty() ? driveName : QFileInfo(blockObjectPath).fileName();
    m_imageWriteActive = true;
    m_imageWriteProgress = 0.0;
    m_imageWriteSpeed.clear();
    m_imageWriteTargetName = targetLabel;
    m_imageWriteStatus = I18n::instance()->tr(QStringLiteral("dlg_write_img_preparing"));
    if (!m_writeCancelFlag)
        m_writeCancelFlag = std::make_shared<std::atomic_bool>(false);
    else
        m_writeCancelFlag->store(false);
    auto cancelFlag = m_writeCancelFlag;

    const int jobId = m_fileOps
        ? m_fileOps->beginExternalJob(
              I18n::instance()->arg1(QStringLiteral("job_writing_image"), targetLabel),
              imgInfo.fileName(),
              true,
              [this]() { cancelImageWrite(); })
        : -1;
    m_imageWriteJobId = jobId;
    emit imageWriteStateChanged();

    auto finishWrite = [this, jobId](bool ok, bool cancelled, const QString& errMsg) {
        if (jobId > 0 && m_fileOps)
            m_fileOps->finishExternalJob(jobId, !ok || cancelled);
        m_imageWriteActive = false;
        m_imageWriteJobId = -1;
        m_imageWriteProgress = ok ? 1.0 : 0.0;
        m_imageWriteSpeed.clear();
        m_imageWriteStatus.clear();
        emit imageWriteStateChanged();
        refreshDrives();
        if (ok) {
            const QString doneMsg = I18n::instance()->tr(QStringLiteral("toast_write_img_done"));
            emit imageWriteFinished(true, doneMsg);
            emit toastMessage(doneMsg);
        } else if (cancelled) {
            const QString cMsg = I18n::instance()->tr(QStringLiteral("toast_write_img_cancelled"));
            emit imageWriteFinished(false, cMsg);
            emit toastMessage(cMsg);
        } else {
            emit imageWriteFinished(false, errMsg);
            if (!errMsg.isEmpty())
                emit driveError(errMsg);
        }
    };

    auto openAndStream = std::make_shared<std::function<void()>>();
    *openAndStream = [this, bus, imagePath, blockObjectPath, imgBytes, targetLabel, jobId, cancelFlag, finishWrite]() mutable {
        if (cancelFlag->load()) {
            finishWrite(false, true, QString());
            return;
        }
        QDBusMessage openMsg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
            blockObjectPath, QStringLiteral("org.freedesktop.UDisks2.Block"), QStringLiteral("OpenForRestore"));
        openMsg << QVariantMap{};
        auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(openMsg, 300000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, imagePath, imgBytes, targetLabel, jobId, cancelFlag, finishWrite](QDBusPendingCallWatcher*) {
                watcher->deleteLater();
                QDBusPendingReply<QDBusUnixFileDescriptor> reply = *watcher;
                if (reply.isError()) {
                    const QString ename = reply.error().name();
                    const QString emsg = reply.error().message();
                    if (isUserCancelledAuthError(ename, emsg) || cancelFlag->load())
                        finishWrite(false, true, QString());
                    else
                        finishWrite(false, false, emsg.isEmpty() ? I18n::instance()->tr(QStringLiteral("toast_write_img_failed")) : emsg);
                    return;
                }

                const QDBusUnixFileDescriptor dbusFd = reply.value();
                const int dupFd = dbusFd.isValid() ? ::dup(dbusFd.fileDescriptor()) : -1;
                if (dupFd < 0) {
                    finishWrite(false, false, I18n::instance()->tr(QStringLiteral("toast_write_img_failed")));
                    return;
                }

                QPointer<PlacesModel> self(this);
                auto* thread = QThread::create([self, imagePath, dupFd, imgBytes, targetLabel, jobId, cancelFlag, finishWrite]() {
                    QFile src(imagePath);
                    if (!src.open(QIODevice::ReadOnly)) {
                        ::close(dupFd);
                        if (self) {
                            QMetaObject::invokeMethod(self, [self, finishWrite]() {
                                if (self)
                                    finishWrite(false, false, I18n::instance()->tr(QStringLiteral("toast_write_img_failed")));
                            }, Qt::QueuedConnection);
                        }
                        return;
                    }

                    constexpr qint64 kChunkBytes = 4 * 1024 * 1024;
                    QByteArray buf(kChunkBytes, Qt::Uninitialized);
                    qint64 writtenTotal = 0;
                    bool ok = true;
                    bool cancelled = false;
                    QString errStr;

                    QElapsedTimer totalTimer;
                    totalTimer.start();
                    QElapsedTimer uiTimer;
                    uiTimer.start();

                    while (writtenTotal < imgBytes) {
                        if (cancelFlag->load()) {
                            ok = false;
                            cancelled = true;
                            break;
                        }
                        const qint64 n = src.read(buf.data(), kChunkBytes);
                        if (n < 0) {
                            ok = false;
                            errStr = src.errorString();
                            break;
                        }
                        if (n == 0)
                            break;

                        qint64 off = 0;
                        while (off < n) {
                            if (cancelFlag->load()) {
                                ok = false;
                                cancelled = true;
                                break;
                            }
                            const ssize_t w = ::write(dupFd, buf.constData() + off, static_cast<size_t>(n - off));
                            if (w < 0) {
                                if (errno == EINTR)
                                    continue;
                                ok = false;
                                errStr = QString::fromLocal8Bit(std::strerror(errno));
                                break;
                            }
                            off += static_cast<qint64>(w);
                        }
                        if (!ok)
                            break;

                        writtenTotal += n;
                        if (uiTimer.elapsed() >= 150 || writtenTotal >= imgBytes) {
                            uiTimer.restart();
                            const qreal frac = imgBytes > 0 ? std::clamp(static_cast<qreal>(writtenTotal) / imgBytes, 0.0, 1.0) : 0.0;
                            const qint64 ms = std::max<qint64>(1, totalTimer.elapsed());
                            const qint64 bps = (writtenTotal * 1000) / ms;
                            const QString speedStr = formatBytes(bps) + QStringLiteral("/s");
                            const QString detailStr = QStringLiteral("%1 / %2")
                                .arg(formatBytes(writtenTotal), formatBytes(imgBytes));
                            if (self) {
                                QMetaObject::invokeMethod(self, [self, jobId, frac, speedStr, detailStr]() {
                                    if (!self)
                                        return;
                                    self->m_imageWriteProgress = frac;
                                    self->m_imageWriteSpeed = speedStr;
                                    self->m_imageWriteStatus = detailStr;
                                    emit self->imageWriteStateChanged();
                                    if (jobId > 0 && self->m_fileOps)
                                        self->m_fileOps->updateExternalJob(jobId, detailStr, frac, speedStr, false);
                                }, Qt::QueuedConnection);
                            }
                        }
                    }

                    if (ok) {
                        if (self) {
                            QMetaObject::invokeMethod(self, [self, jobId]() {
                                if (!self)
                                    return;
                                self->m_imageWriteStatus = I18n::instance()->tr(QStringLiteral("dlg_write_img_syncing"));
                                self->m_imageWriteProgress = 1.0;
                                emit self->imageWriteStateChanged();
                                if (jobId > 0 && self->m_fileOps) {
                                    self->m_fileOps->updateExternalJob(jobId, self->m_imageWriteStatus, 1.0, QString(), true);
                                }
                            }, Qt::QueuedConnection);
                        }
                        ::fsync(dupFd);
                    }
                    ::close(dupFd);

                    if (self) {
                        QMetaObject::invokeMethod(self, [self, ok, cancelled, errStr, finishWrite]() {
                            if (self)
                                finishWrite(ok, cancelled, errStr);
                        }, Qt::QueuedConnection);
                    }
                });
                connect(thread, &QThread::finished, thread, &QObject::deleteLater);
                thread->start();
            });
    };

    if (mountedChildren.isEmpty()) {
        (*openAndStream)();
        return;
    }

    auto remaining = std::make_shared<QStringList>(mountedChildren);
    auto unmountNext = std::make_shared<std::function<void()>>();
    *unmountNext = [this, bus, remaining, unmountNext, openAndStream, cancelFlag, finishWrite]() mutable {
        if (cancelFlag->load()) {
            finishWrite(false, true, QString());
            return;
        }
        if (remaining->isEmpty()) {
            (*openAndStream)();
            return;
        }
        const QString fsObj = remaining->takeFirst();
        QDBusMessage umMsg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"),
            fsObj, QStringLiteral("org.freedesktop.UDisks2.Filesystem"), QStringLiteral("Unmount"));
        umMsg << QVariantMap{};
        auto* w = new QDBusPendingCallWatcher(bus.asyncCall(umMsg), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [w, unmountNext, finishWrite](QDBusPendingCallWatcher*) {
            w->deleteLater();
            QDBusPendingReply<> r = *w;
            if (r.isError() && !r.error().name().contains(QLatin1String("NotMounted"), Qt::CaseInsensitive)) {
                const QString emsg = r.error().message();
                finishWrite(false, isUserCancelledAuthError(r.error().name(), emsg), emsg);
                return;
            }
            (*unmountNext)();
        });
    };
    (*unmountNext)();
}

} // namespace nest::core
