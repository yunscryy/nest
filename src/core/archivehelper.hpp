#pragma once

#include <qdatetime.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qvariant.h>

#include <atomic>
#include <functional>
#include <vector>

namespace nest::core {

struct ArchiveUriParts {
    bool valid = false;
    QString archivePath;
    QString innerPath; // no leading or trailing slash
};

struct ArchiveItemEntry {
    QString name;
    QString innerPath;
    QString uri;
    bool isDir = false;
    bool isSymlink = false;
    bool isEncrypted = false;
    qint64 size = 0;
    QDateTime modified;
};

class ArchiveHelper {
public:
    static bool isArchiveFile(const QString& localPath);
    static bool isArchiveUri(const QString& uri);
    static ArchiveUriParts parseArchiveUri(const QString& uri);
    static QString makeArchiveUri(const QString& archivePath, const QString& innerPath = QString());
    static QString parentUriOfArchive(const QString& uri);
    static QString archiveStemName(const QString& archivePath);

    static QVariantList supportedCreateFormats();
    static QString formatExtension(const QString& formatId);

    // In-memory session password store (protected by mutex)
    static void setArchivePassword(const QString& archivePath, const QString& password);
    static QString archivePassword(const QString& archivePath);
    static void clearArchivePassword(const QString& archivePath);

    static bool hasEncryptedEntries(const QString& archivePath, const QString& password, bool* outHeaderEncrypted = nullptr);
    static bool verifyArchivePassword(const QString& archivePath, const QString& password);

    static bool listDirectory(const QString& archivePath, const QString& innerDir, const QString& password,
        QList<ArchiveItemEntry>* outEntries, bool* outNeedsPassword, QString* outError,
        const std::atomic_bool* cancelFlag = nullptr);

    static bool extractSingleFileToTemp(const QString& archivePath, const QString& innerPath, const QString& password,
        QString* outTempPath, bool* outNeedsPassword, QString* outError);

    using ProgressCb = std::function<void(const QString& currentName, qreal progress, qint64 bytesDone, qint64 totalBytes)>;
    using ConflictCb = std::function<QString(const QString& srcLabel, const QString& dstPath, bool isDir)>;

    static bool compressFiles(const QStringList& sources, const QString& destArchivePath, const QString& formatId,
        const QString& password, bool encryptNames, const std::atomic_bool& cancelFlag, const ProgressCb& onProgress, QString* outError);

    static bool extractArchive(const QString& archivePath, const QString& destDir, const QString& password,
        const QString& innerSubPath, const std::atomic_bool& cancelFlag, const ProgressCb& onProgress,
        const ConflictCb& onConflict, bool* outNeedsPassword, QString* outError);

    static bool extractArchiveEntries(const QString& archivePath, const QStringList& innerPaths,
        const QString& destDir, const QString& password, const std::atomic_bool& cancelFlag,
        const ProgressCb& onProgress, const ConflictCb& onConflict, bool* outNeedsPassword,
        QString* outError);
};

} // namespace nest::core
