#pragma once

#include <qdatetime.h>
#include <qlist.h>
#include <qstring.h>

namespace nest::core {

struct TrashEntry {
    QString trashName;
    QString trashFilePath;
    QString originalPath;
    QDateTime deletionDate;
    qint64 size = 0;
    bool isDir = false;
};

class TrashHelper {
public:
    static QString defaultTrashRoot();
    static QString filesDir(const QString& trashRoot = QString());
    static QString infoDir(const QString& trashRoot = QString());

    static bool trashPath(const QString& sourcePath, QString* errorOut = nullptr,
        const QString& trashRoot = QString(), QString* outTrashName = nullptr);
    static QList<TrashEntry> listTrash(const QString& trashRoot = QString());
    static int itemCount(const QString& trashRoot = QString());
    static qint64 totalSize(const QString& trashRoot = QString());
    static bool restoreItem(const QString& trashName, QString* errorOut = nullptr,
        const QString& trashRoot = QString(), QString* outRestoredPath = nullptr);
    static bool deleteItem(const QString& trashName, QString* errorOut = nullptr,
        const QString& trashRoot = QString());
    static bool emptyTrash(QString* errorOut = nullptr, const QString& trashRoot = QString());

    static bool removeRecursivelyNoFollow(const QString& path, QString* errorOut = nullptr);
    static bool copyRecursivelyNoFollow(const QString& src, const QString& dst, QString* errorOut = nullptr);
};

} // namespace nest::core
