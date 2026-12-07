#include "trashhelper.hpp"

#include <qdir.h>
#include <qdiriterator.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qstandardpaths.h>
#include <qurl.h>

#include <cerrno>
#include <cstdio>

namespace nest::core {

namespace {

QString resolveRoot(const QString& trashRoot) {
    return trashRoot.isEmpty() ? TrashHelper::defaultTrashRoot() : trashRoot;
}

bool ensureTrashDirs(const QString& root, QString* errorOut) {
    QDir dir;
    if (!dir.mkpath(root + QStringLiteral("/files")) || !dir.mkpath(root + QStringLiteral("/info"))) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to create Trash directory at %1").arg(root);
        return false;
    }
    return true;
}

QString uniqueTrashName(const QString& root, const QString& baseFileName) {
    const QString fDir = root + QStringLiteral("/files");
    const QString iDir = root + QStringLiteral("/info");

    auto existsEither = [&](const QString& candidate) {
        return QFileInfo::exists(fDir + QLatin1Char('/') + candidate) ||
               QFileInfo(fDir + QLatin1Char('/') + candidate).isSymLink() ||
               QFileInfo::exists(iDir + QLatin1Char('/') + candidate + QStringLiteral(".trashinfo"));
    };

    if (!existsEither(baseFileName))
        return baseFileName;

    const QFileInfo fi(baseFileName);
    const QString stem = fi.completeBaseName();
    const QString ext = fi.suffix();
    for (int i = 2; i < 100000; ++i) {
        const QString candidate = ext.isEmpty()
                                      ? QStringLiteral("%1.%2").arg(baseFileName).arg(i)
                                      : QStringLiteral("%1.%2.%3").arg(stem).arg(i).arg(ext);
        if (!existsEither(candidate))
            return candidate;
    }
    return baseFileName + QStringLiteral(".dup");
}

QString uniqueRestoreTarget(const QString& targetPath) {
    if (!QFileInfo::exists(targetPath) && !QFileInfo(targetPath).isSymLink())
        return targetPath;

    const QFileInfo fi(targetPath);
    const QString dirPath = fi.absolutePath();
    const QString stem = fi.completeBaseName();
    const QString ext = fi.suffix();

    for (int i = 1; i < 10000; ++i) {
        const QString suffix = (i == 1) ? QStringLiteral(" (restored)") : QStringLiteral(" (restored %1)").arg(i);
        const QString fileName = ext.isEmpty() ? (fi.fileName() + suffix) : (stem + suffix + QLatin1Char('.') + ext);
        const QString candidate = dirPath + QLatin1Char('/') + fileName;
        if (!QFileInfo::exists(candidate) && !QFileInfo(candidate).isSymLink())
            return candidate;
    }
    return targetPath;
}

} // namespace

QString TrashHelper::defaultTrashRoot() {
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    return dataHome + QStringLiteral("/Trash");
}

QString TrashHelper::filesDir(const QString& trashRoot) {
    return resolveRoot(trashRoot) + QStringLiteral("/files");
}

QString TrashHelper::infoDir(const QString& trashRoot) {
    return resolveRoot(trashRoot) + QStringLiteral("/info");
}

bool TrashHelper::removeRecursivelyNoFollow(const QString& path, QString* errorOut) {
    const QFileInfo fi(path);
    if (fi.isSymLink() || !fi.isDir()) {
        if (!QFile::remove(path)) {
            if (errorOut)
                *errorOut = QStringLiteral("Failed to remove %1").arg(path);
            return false;
        }
        return true;
    }

    QDir dir(path);
    const QFileInfoList entries =
        dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : entries) {
        if (!removeRecursivelyNoFollow(entry.filePath(), errorOut))
            return false;
    }
    if (!dir.rmdir(path)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to remove directory %1").arg(path);
        return false;
    }
    return true;
}

bool TrashHelper::copyRecursivelyNoFollow(const QString& src, const QString& dst, QString* errorOut) {
    const QFileInfo fi(src);
    if (fi.isSymLink()) {
        if (!QFile::link(fi.symLinkTarget(), dst)) {
            if (errorOut)
                *errorOut = QStringLiteral("Failed to create symlink %1").arg(dst);
            return false;
        }
        return true;
    }

    if (fi.isDir()) {
        QDir dir;
        if (!dir.mkpath(dst)) {
            if (errorOut)
                *errorOut = QStringLiteral("Failed to create directory %1").arg(dst);
            return false;
        }
        QDir srcDir(src);
        const QFileInfoList entries =
            srcDir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo& entry : entries) {
            if (!copyRecursivelyNoFollow(entry.filePath(), dst + QLatin1Char('/') + entry.fileName(), errorOut))
                return false;
        }
        return true;
    }

    if (!QFile::copy(src, dst)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to copy %1 to %2").arg(src, dst);
        return false;
    }
    QFile::setPermissions(dst, fi.permissions());
    return true;
}

bool TrashHelper::trashPath(
    const QString& sourcePath, QString* errorOut, const QString& trashRoot, QString* outTrashName) {
    const QString root = resolveRoot(trashRoot);
    if (!ensureTrashDirs(root, errorOut))
        return false;

    const QString cleanSrc = QDir::cleanPath(sourcePath);
    const QFileInfo fi(cleanSrc);
    if (!fi.exists() && !fi.isSymLink()) {
        if (errorOut)
            *errorOut = QStringLiteral("Path does not exist: %1").arg(cleanSrc);
        return false;
    }

    // Never allow trashing the Trash directory itself
    if (cleanSrc == root || cleanSrc.startsWith(root + QLatin1Char('/'))) {
        if (errorOut)
            *errorOut = QStringLiteral("Item is already in Trash");
        return false;
    }

    const QString absOriginal = QDir::cleanPath(fi.absoluteFilePath());
    const QString trashName = uniqueTrashName(root, fi.fileName());
    const QString dstFile = root + QStringLiteral("/files/") + trashName;
    const QString infoFile = root + QStringLiteral("/info/") + trashName + QStringLiteral(".trashinfo");

    // Write .trashinfo atomically before moving file per FreeDesktop Trash spec
    QFile info(infoFile);
    if (!info.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut)
            *errorOut = QStringLiteral("Cannot write %1: %2").arg(infoFile, info.errorString());
        return false;
    }

    const QByteArray encodedPath = QUrl::toPercentEncoding(absOriginal, QByteArrayLiteral("/"));
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
    const QByteArray content = QByteArrayLiteral("[Trash Info]\nPath=") + encodedPath +
                               QByteArrayLiteral("\nDeletionDate=") + timestamp.toUtf8() + QByteArrayLiteral("\n");
    if (info.write(content) != content.size()) {
        info.close();
        QFile::remove(infoFile);
        if (errorOut)
            *errorOut = QStringLiteral("Failed to write trash metadata");
        return false;
    }
    info.close();

    // Try fast POSIX rename first (handles symlinks, files, and dirs atomically on same FS)
    const QByteArray srcNative = QFile::encodeName(absOriginal);
    const QByteArray dstNative = QFile::encodeName(dstFile);
    if (std::rename(srcNative.constData(), dstNative.constData()) == 0) {
        if (outTrashName)
            *outTrashName = trashName;
        return true;
    }

    if (errno == EXDEV) {
        // Cross-device move: copy without following symlinks, then remove original
        if (copyRecursivelyNoFollow(absOriginal, dstFile, errorOut) &&
            removeRecursivelyNoFollow(absOriginal, errorOut)) {
            if (outTrashName)
                *outTrashName = trashName;
            return true;
        }
        removeRecursivelyNoFollow(dstFile, nullptr);
    } else if (errorOut) {
        *errorOut = QStringLiteral("Failed to move %1 to Trash").arg(fi.fileName());
    }

    QFile::remove(infoFile);
    return false;
}

QList<TrashEntry> TrashHelper::listTrash(const QString& trashRoot) {
    QList<TrashEntry> result;
    const QString root = resolveRoot(trashRoot);
    const QDir fDir(root + QStringLiteral("/files"));
    const QString iDir = root + QStringLiteral("/info");
    if (!fDir.exists())
        return result;

    const QFileInfoList entries =
        fDir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    result.reserve(entries.size());

    for (const QFileInfo& fi : entries) {
        TrashEntry entry;
        entry.trashName = fi.fileName();
        entry.trashFilePath = fi.filePath();
        entry.isDir = !fi.isSymLink() && fi.isDir();
        entry.size = entry.isDir ? 0 : fi.size();
        entry.deletionDate = fi.lastModified();

        const QString infoPath = iDir + QLatin1Char('/') + entry.trashName + QStringLiteral(".trashinfo");
        QFile info(infoPath);
        if (info.open(QIODevice::ReadOnly)) {
            while (!info.atEnd()) {
                const QByteArray line = info.readLine().trimmed();
                if (line.startsWith("Path=")) {
                    entry.originalPath = QUrl::fromPercentEncoding(line.mid(5));
                } else if (line.startsWith("DeletionDate=")) {
                    const QDateTime dt =
                        QDateTime::fromString(QString::fromUtf8(line.mid(13)), QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
                    if (dt.isValid())
                        entry.deletionDate = dt;
                }
            }
        }
        result.append(entry);
    }

    return result;
}

int TrashHelper::itemCount(const QString& trashRoot) {
    const QDir fDir(filesDir(trashRoot));
    if (!fDir.exists())
        return 0;
    return static_cast<int>(
        fDir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).size());
}

qint64 TrashHelper::totalSize(const QString& trashRoot) {
    const QString fRoot = filesDir(trashRoot);
    if (!QFileInfo::exists(fRoot))
        return 0;
    qint64 total = 0;
    QDirIterator it(fRoot, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (!fi.isSymLink())
            total += std::max<qint64>(0, fi.size());
    }
    return total;
}

bool TrashHelper::restoreItem(
    const QString& trashName, QString* errorOut, const QString& trashRoot, QString* outRestoredPath) {
    const QString root = resolveRoot(trashRoot);
    const QString srcFile = root + QStringLiteral("/files/") + trashName;
    const QString infoPath = root + QStringLiteral("/info/") + trashName + QStringLiteral(".trashinfo");

    const QFileInfo srcInfo(srcFile);
    if (!srcInfo.exists() && !srcInfo.isSymLink()) {
        if (errorOut)
            *errorOut = QStringLiteral("Trashed item not found: %1").arg(trashName);
        return false;
    }

    QString originalPath;
    QFile info(infoPath);
    if (info.open(QIODevice::ReadOnly)) {
        while (!info.atEnd()) {
            const QByteArray line = info.readLine().trimmed();
            if (line.startsWith("Path="))
                originalPath = QUrl::fromPercentEncoding(line.mid(5));
        }
        info.close();
    }

    if (originalPath.isEmpty())
        originalPath = QDir::homePath() + QLatin1Char('/') + trashName;

    // Resolve relative paths stored by older tools against trashRoot parent if needed
    if (!QDir::isAbsolutePath(originalPath))
        originalPath = QDir::homePath() + QLatin1Char('/') + originalPath;

    const QString targetPath = uniqueRestoreTarget(originalPath);
    QDir().mkpath(QFileInfo(targetPath).absolutePath());

    const QByteArray srcNative = QFile::encodeName(srcFile);
    const QByteArray dstNative = QFile::encodeName(targetPath);
    bool moved = (std::rename(srcNative.constData(), dstNative.constData()) == 0);

    if (!moved && errno == EXDEV) {
        if (copyRecursivelyNoFollow(srcFile, targetPath, errorOut) && removeRecursivelyNoFollow(srcFile, errorOut))
            moved = true;
        else
            removeRecursivelyNoFollow(targetPath, nullptr);
    }

    if (!moved) {
        if (errorOut && errorOut->isEmpty())
            *errorOut = QStringLiteral("Failed to restore %1").arg(trashName);
        return false;
    }

    QFile::remove(infoPath);
    if (outRestoredPath)
        *outRestoredPath = targetPath;
    return true;
}

bool TrashHelper::deleteItem(const QString& trashName, QString* errorOut, const QString& trashRoot) {
    const QString root = resolveRoot(trashRoot);
    const QString srcFile = root + QStringLiteral("/files/") + trashName;
    const QString infoPath = root + QStringLiteral("/info/") + trashName + QStringLiteral(".trashinfo");

    bool ok = true;
    if (QFileInfo::exists(srcFile) || QFileInfo(srcFile).isSymLink())
        ok = removeRecursivelyNoFollow(srcFile, errorOut);
    if (ok)
        QFile::remove(infoPath);
    return ok;
}

bool TrashHelper::emptyTrash(QString* errorOut, const QString& trashRoot) {
    const QString root = resolveRoot(trashRoot);
    const QDir fDir(root + QStringLiteral("/files"));
    if (fDir.exists()) {
        const QFileInfoList files =
            fDir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo& fi : files) {
            if (!removeRecursivelyNoFollow(fi.filePath(), errorOut))
                return false;
        }
    }

    const QDir iDir(root + QStringLiteral("/info"));
    if (iDir.exists()) {
        const QFileInfoList infos =
            iDir.entryInfoList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot);
        for (const QFileInfo& fi : infos)
            QFile::remove(fi.filePath());
    }
    return true;
}

} // namespace nest::core
