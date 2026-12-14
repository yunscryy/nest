#pragma once

#include <qabstractitemmodel.h>
#include <qdatetime.h>
#include <qelapsedtimer.h>
#include <qmutex.h>
#include <qqmlintegration.h>
#include <qthreadpool.h>
#include <qwaitcondition.h>

#include <atomic>
#include <functional>
#include <memory>

namespace nest::core {

class FileOpsManager : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int activeCount READ activeCount NOTIFY activeCountChanged)
    Q_PROPERTY(qreal overallProgress READ overallProgress NOTIFY overallProgressChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY activeCountChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)

public:
    enum Roles {
        JobIdRole = Qt::UserRole + 1,
        TitleRole,
        DetailRole,
        ProgressRole,
        SpeedTextRole,
        IndeterminateRole,
        DoneRole,
        CancelledRole,
    };

    static constexpr qint64 kLargeTransferThresholdBytes = 512LL * 1024 * 1024;
    static constexpr qint64 kLargeArchiveThresholdBytes = 128LL * 1024 * 1024;
    static constexpr qint64 kSlowJobPromoteMs = 1500;

    explicit FileOpsManager(QObject* parent = nullptr);
    ~FileOpsManager() override;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return rowCount(); }
    [[nodiscard]] int activeCount() const;
    [[nodiscard]] qreal overallProgress() const;
    [[nodiscard]] bool busy() const { return activeCount() > 0; }
    [[nodiscard]] bool canUndo() const { return !m_undoStack.isEmpty(); }
    [[nodiscard]] bool canRedo() const { return !m_redoStack.isEmpty(); }

    Q_INVOKABLE int copyFiles(const QStringList& sources, const QString& destDir);
    Q_INVOKABLE int moveFiles(const QStringList& sources, const QString& destDir);
    Q_INVOKABLE int duplicateFiles(const QStringList& paths);
    Q_INVOKABLE int trashFiles(const QStringList& paths);
    Q_INVOKABLE int deleteFilesPermanently(const QStringList& paths);
    Q_INVOKABLE int restoreTrashItems(const QStringList& trashNames);
    Q_INVOKABLE int emptyTrash();
    Q_INVOKABLE int compressFiles(const QStringList& sources, const QString& destArchivePath, const QString& format,
        const QString& password = QString(), bool encryptNames = false);
    Q_INVOKABLE int extractArchive(const QString& archivePath, const QString& destDir,
        const QString& password = QString(), const QString& innerSubPath = QString());
    Q_INVOKABLE int extractArchiveEntries(const QString& archivePath, const QStringList& innerPaths,
        const QString& destDir, const QString& password = QString());

    Q_INVOKABLE QString createFolder(const QString& parentDir, const QString& name);
    Q_INVOKABLE QString createFile(const QString& parentDir, const QString& name);
    Q_INVOKABLE QString renameItem(const QString& path, const QString& newName);
    Q_INVOKABLE bool batchRename(const QVariantList& renamePairs);
    Q_INVOKABLE QString createSymlink(const QString& targetPath, const QString& destDir = QString());
    Q_INVOKABLE int createSymlinks(const QStringList& targetPaths, const QString& destDir);

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    Q_INVOKABLE void resolveConflict(int jobId, const QString& action, bool applyToAll);
    Q_INVOKABLE void cancelJob(int jobId);
    Q_INVOKABLE void clearCompletedJobs();

    int beginExternalJob(const QString& title, const QString& detail, bool indeterminate,
        std::function<void()> onCancel = {});
    void updateExternalJob(int jobId, const QString& detail, qreal progress, const QString& speedText, bool indeterminate);
    void finishExternalJob(int jobId, bool cancelled);

    void setTrashRootOverride(const QString& root) { m_trashRootOverride = root; }

signals:
    void countChanged();
    void activeCountChanged();
    void overallProgressChanged();
    void historyChanged();
    void directoriesModified(const QStringList& dirs);
    void toastMessage(const QString& message);
    void errorMessage(const QString& heading, const QString& body);
    void operationCompleted(const QString& targetDir, const QStringList& createdPaths);
    void trashChanged();
    void conflictDetected(int jobId, const QString& srcPath, const QString& dstPath, const QString& srcMeta,
        const QString& dstMeta, bool isDir);
    void archivePasswordRequired(const QString& archivePath, const QString& destDir, const QString& innerSubPath);

private:
    enum class UndoKind {
        Rename,
        Move,
        Copy,
        Trash,
        CreateFolder,
        CreateFile,
    };

    struct UndoPair {
        QString first;
        QString second;
    };

    struct UndoEntry {
        UndoKind kind = UndoKind::Move;
        QList<UndoPair> pairs;
    };

    struct JobState {
        int id = 0;
        QString title;
        QString detail;
        qreal progress = 0.0;
        QString speedText;
        bool indeterminate = false;
        std::atomic_bool shownInDock{ false };
        bool done = false;
        bool cancelled = false;
        std::atomic_bool cancelRequested{ false };
        std::function<void()> onCancel;
        QElapsedTimer wallTimer;

        QMutex conflictMutex;
        QWaitCondition conflictWait;
        bool waitingConflict = false;
        QString conflictDecision;
        QString applyAllAction;
    };

    std::shared_ptr<JobState> createJob(const QString& title, bool indeterminate, bool showInDock = false);
    void promoteJobToDock(const std::shared_ptr<JobState>& job);
    void updateJob(int jobId, const QString& detail, qreal progress, const QString& speedText);
    void finishJob(int jobId, bool cancelled);
    void removeJobLater(int jobId);
    int findJobIndex(int jobId) const;
    std::shared_ptr<JobState> findAnyJob(int jobId) const;

    struct CopyWorkItem {
        QString src;
        QString dst;
        bool isDir = false;
        bool isSymlink = false;
        qint64 size = 0;
    };

    QString askConflictAction(const std::shared_ptr<JobState>& job, const QString& src, const QString& dst, bool isDir,
        const QString& srcMetaOverride = QString());
    int startExtractJob(const QString& archivePath, const QString& destDir, const QString& password,
        const QString& innerSubPath, const QStringList& innerPaths);
    bool copyFileStreamed(const std::shared_ptr<JobState>& job, const QString& src, const QString& dst,
        qint64& bytesDone, qint64 totalBytes, qint64 startMs, QString* errorOut, int* outErrno = nullptr);
    bool transferItems(const std::shared_ptr<JobState>& job, const QStringList& sources, const QString& destDir,
        bool isMove, QStringList& createdPaths, QString* errorOut, QList<UndoPair>* transferredPairs = nullptr,
        bool* outPkexecCancelled = nullptr);
    void pushUndo(UndoEntry entry);
    static bool movePathAtomicOrCopy(const QString& src, const QString& dst, QString* errorOut);
    static QString undoActionLabel(UndoKind kind);

    QList<std::shared_ptr<JobState>> m_allJobs;
    QList<std::shared_ptr<JobState>> m_jobs;
    int m_nextJobId = 1;
    QThreadPool m_pool;
    QString m_trashRootOverride;
    QList<UndoEntry> m_undoStack;
    QList<UndoEntry> m_redoStack;
};

} // namespace nest::core
