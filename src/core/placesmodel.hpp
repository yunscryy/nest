#pragma once

#include <qdbusmessage.h>
#include <qdbusservicewatcher.h>
#include <qfilesystemwatcher.h>
#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qset.h>
#include <qtimer.h>
#include <qvariant.h>

#include <atomic>
#include <memory>

namespace nest::core {

class FileOpsManager;

class PlacesModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantList places READ places NOTIFY placesChanged)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantList drives READ drives NOTIFY drivesChanged)
    Q_PROPERTY(QVariantList editableDrives READ editableDrives NOTIFY drivesChanged)
    Q_PROPERTY(QVariantList addableDrives READ addableDrives NOTIFY drivesChanged)
    Q_PROPERTY(int trashCount READ trashCount NOTIFY placesChanged)
    Q_PROPERTY(bool imageWriteActive READ imageWriteActive NOTIFY imageWriteStateChanged)
    Q_PROPERTY(qreal imageWriteProgress READ imageWriteProgress NOTIFY imageWriteStateChanged)
    Q_PROPERTY(QString imageWriteSpeed READ imageWriteSpeed NOTIFY imageWriteStateChanged)
    Q_PROPERTY(QString imageWriteStatus READ imageWriteStatus NOTIFY imageWriteStateChanged)
    Q_PROPERTY(QString imageWriteTargetName READ imageWriteTargetName NOTIFY imageWriteStateChanged)

public:
    explicit PlacesModel(QObject* parent = nullptr);

    [[nodiscard]] QVariantList places() const { return m_places; }
    [[nodiscard]] QVariantList bookmarks() const { return m_bookmarks; }
    [[nodiscard]] QVariantList drives() const { return m_drives; }
    [[nodiscard]] QVariantList editableDrives() const { return m_editableDrives; }
    [[nodiscard]] QVariantList addableDrives() const { return m_addableDrives; }
    [[nodiscard]] int trashCount() const { return m_trashCount; }
    [[nodiscard]] bool imageWriteActive() const { return m_imageWriteActive; }
    [[nodiscard]] qreal imageWriteProgress() const { return m_imageWriteProgress; }
    [[nodiscard]] QString imageWriteSpeed() const { return m_imageWriteSpeed; }
    [[nodiscard]] QString imageWriteStatus() const { return m_imageWriteStatus; }
    [[nodiscard]] QString imageWriteTargetName() const { return m_imageWriteTargetName; }

    Q_INVOKABLE void refreshPlaces();
    Q_INVOKABLE void refreshBookmarks();
    Q_INVOKABLE void refreshDrives();

    Q_INVOKABLE bool isBookmarked(const QString& path) const;
    Q_INVOKABLE void addBookmark(const QString& path, const QString& label = QString());
    Q_INVOKABLE void removeBookmark(const QString& path);
    Q_INVOKABLE void moveBookmark(int fromIndex, int toIndex);
    Q_INVOKABLE QString bookmarkIcon(const QString& path) const;
    Q_INVOKABLE void setBookmarkIcon(const QString& path, const QString& iconName);
    Q_INVOKABLE void movePlace(const QString& fromId, const QString& toId);
    Q_INVOKABLE void moveDrive(const QString& fromId, const QString& toId);
    Q_INVOKABLE void moveEditableDrive(int fromIndex, int toIndex);

    Q_INVOKABLE void mountDrive(const QString& dbusObjectPath);
    Q_INVOKABLE void unmountDrive(const QString& dbusObjectPath);
    Q_INVOKABLE void ejectDrive(const QString& dbusObjectPath);
    Q_INVOKABLE bool hasRetryableDriveAction() const;
    Q_INVOKABLE void retryLastDriveAction();
    Q_INVOKABLE void unlockEncryptedDrive(const QString& dbusObjectPath, const QString& passphrase);
    Q_INVOKABLE void safelyRemoveDrive(const QString& dbusObjectPath);
    Q_INVOKABLE void formatDrive(const QString& dbusObjectPath, const QString& fsType,
        const QString& label, bool fullErase);
    Q_INVOKABLE QVariantList removableWriteTargets() const;
    Q_INVOKABLE void writeImageToDrive(const QString& imagePath, const QString& blockObjectPath,
        const QString& driveName);
    Q_INVOKABLE void cancelImageWrite();
    Q_INVOKABLE void setFileOpsManager(FileOpsManager* ops);

    void setBookmarksFileOverride(const QString& filePath);

signals:
    void placesChanged();
    void bookmarksChanged();
    void drivesChanged();
    void driveMounted(const QString& mountPoint);
    void driveError(const QString& message);
    void toastMessage(const QString& message);
    void formatFinished(bool ok, const QString& message);
    void imageWriteStateChanged();
    void imageWriteFinished(bool ok, const QString& message);

private Q_SLOTS:
    void scheduleDriveRefresh();
    void onDbusDriveSignal(const QDBusMessage& msg);

private:
    void setupWatchers();
    void queryUDisksDrives(QVariantList& outDrives);
    void queryGvfsDrives(QVariantList& outDrives);
    void probeGioVolumesAsync();
    bool saveBookmarksList(const QList<QPair<QString, QString>>& items) const;
    [[nodiscard]] QList<QPair<QString, QString>> readBookmarksRaw() const;

    QVariantList m_places;
    QVariantList m_bookmarks;
    QVariantList m_drives;
    QVariantList m_editableDrives;
    QVariantList m_addableDrives;
    QVariantList m_gioUnmountedPhones;
    int m_trashCount = 0;

    QString m_bookmarksFile;
    QFileSystemWatcher m_watcher;
    QDBusServiceWatcher* m_udisksWatcher = nullptr;
    QTimer m_driveDebounce;
    struct EjectingEntry {
        QString driveId;
        QStringList matchPaths;
        QVariantMap snapshot;
        QString state;
    };
    QList<EjectingEntry> m_ejectingDrives;
    QString m_lastDriveAction;
    QString m_lastDriveObj;
    QPointer<FileOpsManager> m_fileOps;
    int m_formatJobId = -1;
    QString m_formatTargetObj;
    QString m_formatTargetFs;
    QString m_formatUdisksJobPath;
    QString m_formatOp;
    qreal m_formatProgress = 0.0;
    bool m_formatProgressValid = false;
    qulonglong m_formatRate = 0;
    bool m_formatCancelRequested = false;
    bool m_gioProbeRunning = false;
    bool m_udisksRetryScheduled = false;
    bool m_imageWriteActive = false;
    qreal m_imageWriteProgress = 0.0;
    QString m_imageWriteSpeed;
    QString m_imageWriteStatus;
    QString m_imageWriteTargetName;
    int m_imageWriteJobId = -1;
    std::shared_ptr<std::atomic_bool> m_writeCancelFlag;
};

} // namespace nest::core
