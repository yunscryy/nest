#pragma once

#include <qabstractitemmodel.h>
#include <qdatetime.h>
#include <qfilesystemwatcher.h>
#include <qqmlintegration.h>
#include <qset.h>
#include <qtimer.h>

#include <atomic>
#include <memory>

namespace nest::core {

struct FileEntry {
    QString name;
    QString path;
    QString suffix;
    qint64 size = 0;
    QString formattedSize;
    QDateTime modified;
    QString formattedDate;
    bool isDir = false;
    bool isSymlink = false;
    QString symlinkTarget;
    bool isHidden = false;
    bool isExecutable = false;
    bool isEncrypted = false;
    bool isPartialDownload = false;
    bool isDownloadingActively = false;
    qint64 lastGrowthMs = 0;
    QString mimeType;
    QString mimeDescription;
    QString iconName;
    bool isThumbnailable = false;
    QString originalPath;
    QString trashName;
    int treeDepth = 0;
    uint8_t childFlags = 0;
};

class FileModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(FileModel)

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(bool foldersFirst READ foldersFirst WRITE setFoldersFirst NOTIFY foldersFirstChanged)
    Q_PROPERTY(SortField sortField READ sortField WRITE setSortField NOTIFY sortFieldChanged)
    Q_PROPERTY(SortOrder sortOrder READ sortOrder WRITE setSortOrder NOTIFY sortOrderChanged)
    Q_PROPERTY(QString filterQuery READ filterQuery WRITE setFilterQuery NOTIFY filterQueryChanged)
    Q_PROPERTY(bool recursiveSearch READ recursiveSearch WRITE setRecursiveSearch NOTIFY recursiveSearchChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasLoadedOnce READ hasLoadedOnce NOTIFY hasLoadedOnceChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(qint64 selectedTotalSize READ selectedTotalSize NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionSummary READ selectionSummary NOTIFY selectionChanged)
    Q_PROPERTY(bool isTrash READ isTrash NOTIFY pathChanged)
    Q_PROPERTY(bool isArchive READ isArchive NOTIFY pathChanged)
    Q_PROPERTY(QString archiveFilePath READ archiveFilePath NOTIFY pathChanged)
    Q_PROPERTY(bool archiveNeedsPassword READ archiveNeedsPassword NOTIFY archiveNeedsPasswordChanged)
    Q_PROPERTY(bool isRecent READ isRecent NOTIFY pathChanged)
    Q_PROPERTY(QStringList filterExtensions READ filterExtensions WRITE setFilterExtensions NOTIFY filterExtensionsChanged)
    Q_PROPERTY(int anchorIndex READ anchorIndex NOTIFY selectionChanged)
    Q_PROPERTY(bool showFileExtensions READ showFileExtensions WRITE setShowFileExtensions NOTIFY showFileExtensionsChanged)
    Q_PROPERTY(bool predominantlyMedia READ predominantlyMedia NOTIFY modelResetCompleted)
    Q_PROPERTY(qreal savedScrollY READ savedScrollY WRITE setSavedScrollY NOTIFY savedScrollYChanged)
    Q_PROPERTY(QString pendingScrollPath READ pendingScrollPath WRITE setPendingScrollPath NOTIFY pendingScrollPathChanged)
    Q_PROPERTY(QString formattedTrashSize READ formattedTrashSize NOTIFY modelResetCompleted)
    Q_PROPERTY(bool treeEnabled READ treeEnabled WRITE setTreeEnabled NOTIFY treeEnabledChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        DisplayNameRole,
        BaseNameRole,
        ExtensionRole,
        PathRole,
        SuffixRole,
        SizeRole,
        FormattedSizeRole,
        ModifiedRole,
        FormattedDateRole,
        IsDirRole,
        IsSymlinkRole,
        SymlinkTargetRole,
        IsHiddenRole,
        IsExecutableRole,
        MimeTypeRole,
        MimeDescriptionRole,
        IconNameRole,
        IsThumbnailableRole,
        SelectedRole,
        OriginalPathRole,
        TrashNameRole,
        IsEncryptedRole,
        TreeDepthRole,
        IsExpandedRole,
        HasChildrenRole,
        GroupFirstRole,
        GroupLastRole,
        SelectedPrevRole,
        SelectedNextRole,
        IsPartialDownloadRole,
        IsDownloadingActivelyRole,
    };

    enum class SortField {
        Name = 0,
        Size,
        Modified,
        Type,
    };
    Q_ENUM(SortField)

    enum class SortOrder {
        Ascending = 0,
        Descending,
    };
    Q_ENUM(SortOrder)

    explicit FileModel(QObject* parent = nullptr);
    ~FileModel() override;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] QString path() const { return m_path; }
    void setPath(const QString& path);

    [[nodiscard]] bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool showHidden);

    [[nodiscard]] bool foldersFirst() const { return m_foldersFirst; }
    void setFoldersFirst(bool foldersFirst);

    [[nodiscard]] SortField sortField() const { return m_sortField; }
    void setSortField(SortField field);

    [[nodiscard]] SortOrder sortOrder() const { return m_sortOrder; }
    void setSortOrder(SortOrder order);

    [[nodiscard]] QString filterQuery() const { return m_filterQuery; }
    void setFilterQuery(const QString& query);

    [[nodiscard]] bool recursiveSearch() const { return m_recursiveSearch; }
    void setRecursiveSearch(bool recursive);

    [[nodiscard]] bool loading() const { return m_loading; }
    [[nodiscard]] bool hasLoadedOnce() const { return m_hasLoadedOnce; }
    [[nodiscard]] QString errorString() const { return m_errorString; }
    [[nodiscard]] int count() const { return static_cast<int>(m_visible.size()); }
    [[nodiscard]] int selectedCount() const { return static_cast<int>(m_selectedPaths.size()); }
    [[nodiscard]] qint64 selectedTotalSize() const;
    [[nodiscard]] QString selectionSummary() const;
    [[nodiscard]] bool isTrash() const { return m_path == QLatin1String("trash:///"); }
    [[nodiscard]] bool isArchive() const;
    [[nodiscard]] QString archiveFilePath() const;
    [[nodiscard]] bool archiveNeedsPassword() const { return m_archiveNeedsPassword; }
    [[nodiscard]] bool isRecent() const { return m_path == QLatin1String("recent:///"); }
    [[nodiscard]] QStringList filterExtensions() const { return m_filterExtensions; }
    void setFilterExtensions(const QStringList& extensions);
    Q_INVOKABLE void setArchivePasswordAndReload(const QString& password);
    [[nodiscard]] int anchorIndex() const { return m_anchorIndex; }
    [[nodiscard]] bool showFileExtensions() const { return m_showFileExtensions; }
    void setShowFileExtensions(bool show);
    [[nodiscard]] bool treeEnabled() const { return m_treeEnabled; }
    void setTreeEnabled(bool enabled);
    Q_INVOKABLE void toggleExpanded(int index);
    Q_INVOKABLE void expandFolder(int index);
    Q_INVOKABLE void collapseFolder(int index);
    Q_INVOKABLE void collapseAll();
    [[nodiscard]] bool predominantlyMedia() const;
    [[nodiscard]] static bool isMediaHomeFolder(const QString& path);
    [[nodiscard]] qreal savedScrollY() const { return m_savedScrollY; }
    void setSavedScrollY(qreal y);
    [[nodiscard]] QString formattedTrashSize() const;
    [[nodiscard]] QString pendingScrollPath() const { return m_pendingScrollPath; }
    void setPendingScrollPath(const QString& path);
    Q_INVOKABLE void clearPendingScrollPath();

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void selectOnly(int index);
    Q_INVOKABLE void toggleSelect(int index);
    Q_INVOKABLE void selectRange(int fromIndex, int toIndex);
    Q_INVOKABLE void selectItem(int index, bool ctrl, bool shift);
    Q_INVOKABLE void selectIndices(const QList<int>& indices, bool additive);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool isSelected(int index) const;
    Q_INVOKABLE QStringList selectedPaths() const;
    Q_INVOKABLE QStringList selectedTrashNames() const;
    Q_INVOKABLE int indexOfPath(const QString& path) const;
    Q_INVOKABLE QVariantMap get(int index) const;
    Q_INVOKABLE QVariantList mediaEntries(const QString& kind) const;
    Q_INVOKABLE void selectPathsWhenLoaded(const QStringList& paths);
    Q_INVOKABLE void hidePaths(const QStringList& paths);
    Q_INVOKABLE void clearHiddenPaths();

    void setTrashRootOverride(const QString& root) { m_trashRootOverride = root; }
    void setRecentXbelOverride(const QString& xbelPath) { m_recentXbelOverride = xbelPath; }

signals:
    void pathChanged();
    void archiveNeedsPasswordChanged();
    void filterExtensionsChanged();
    void showHiddenChanged();
    void foldersFirstChanged();
    void sortFieldChanged();
    void sortOrderChanged();
    void filterQueryChanged();
    void recursiveSearchChanged();
    void loadingChanged();
    void hasLoadedOnceChanged();
    void errorStringChanged();
    void countChanged();
    void selectionChanged();
    void showFileExtensionsChanged();
    void savedScrollYChanged();
    void pendingScrollPathChanged();
    void treeEnabledChanged();
    void modelResetCompleted();

private:
    static QString stripExtension(const QString& name, bool isDir);
    void startLoad(bool clearImmediately = false);
    void applyFilterAndSort(bool allowIncremental = false);
    void updateWatcher();
    void emitSelectedDataChanged();
    void notifySelectionChanged();
    void scheduleDirSizesIfNeeded();
    void pruneSelectionToVisible();
    void loadTreeChildren(const QString& dirPath);
    [[nodiscard]] QList<FileEntry> buildFilteredSortedLevel(const QList<FileEntry>& src, int depth = 0) const;
    void insertTreeChildrenIncremental(const QString& dirPath);
    void pollPartialDownloads();
    void updatePartialDownloadTimer();
    void onPartialFileChanged(const QString& path);

    QString m_path;
    QString m_trashRootOverride;
    QString m_recentXbelOverride;
    qint64 m_trashTotalSize = 0;
    bool m_archiveNeedsPassword = false;
    QStringList m_filterExtensions;
    bool m_showHidden = false;
    bool m_foldersFirst = true;
    bool m_showFileExtensions = true;
    bool m_treeEnabled = false;
    bool m_probedTreeChildren = false;
    SortField m_sortField = SortField::Name;
    SortOrder m_sortOrder = SortOrder::Ascending;
    QString m_filterQuery;
    bool m_recursiveSearch = true;
    bool m_loading = false;
    bool m_hasLoadedOnce = false;
    QString m_errorString;

    QList<FileEntry> m_allEntries;
    QList<FileEntry> m_visible;
    QSet<QString> m_selectedPaths;
    QSet<QString> m_pendingDeletedPaths;
    QStringList m_pendingSelectPaths;
    int m_anchorIndex = -1;
    qreal m_savedScrollY = 0.0;
    QString m_pendingScrollPath;

    quint64 m_generation = 0;
    std::shared_ptr<std::atomic_bool> m_cancelFlag;
    QHash<QString, qint64> m_dirSizeCache;
    QHash<QString, int> m_dirItemCountCache;
    quint64 m_dirSizeGen = 0;
    std::shared_ptr<std::atomic_bool> m_dirSizeCancel;
    QSet<QString> m_expandedPaths;
    QHash<QString, QList<FileEntry>> m_treeChildren;
    QSet<QString> m_treeLoadingPaths;
    quint64 m_treeGen = 0;
    QFileSystemWatcher m_watcher;
    QFileSystemWatcher m_partialWatcher;
    QTimer m_watchDebounce;
    QTimer m_loadingDelay;
    QTimer m_partialPollTimer;
    QHash<QString, qint64> m_partialLastSizes;
    QHash<QString, qint64> m_partialLastGrowthMs;
    mutable QString m_cachedSelectionSummary;
    bool m_pendingLoadingFlag = false;
    bool m_loadInFlight = false;
    bool m_reloadPending = false;
    bool m_incrementalReload = false;
};

} // namespace nest::core
