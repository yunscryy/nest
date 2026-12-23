#pragma once

#include <qabstractitemmodel.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include "filemodel.hpp"

namespace nest::core {

class TabModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int activeIndex READ activeIndex WRITE setActiveIndex NOTIFY activeTabChanged)
    Q_PROPERTY(int activeTabId READ activeTabId NOTIFY activeTabChanged)
    Q_PROPERTY(nest::core::FileModel* activeModel READ activeModel NOTIFY activeTabChanged)
    Q_PROPERTY(QString activePath READ activePath NOTIFY activeStateChanged)
    Q_PROPERTY(QString activeTitle READ activeTitle NOTIFY activeStateChanged)
    Q_PROPERTY(bool activeIsPluginTab READ activeIsPluginTab NOTIFY activeStateChanged)
    Q_PROPERTY(QString activeViewMode READ activeViewMode WRITE setActiveViewMode NOTIFY activeStateChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY activeStateChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY activeStateChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY activeStateChanged)
    Q_PROPERTY(QVariantList breadcrumbs READ breadcrumbs NOTIFY activeStateChanged)
    Q_PROPERTY(QString defaultViewMode READ defaultViewMode WRITE setDefaultViewMode NOTIFY defaultViewModeChanged)
    Q_PROPERTY(int defaultSortField READ defaultSortField WRITE setDefaultSortField NOTIFY defaultSettingsChanged)
    Q_PROPERTY(int defaultSortOrder READ defaultSortOrder WRITE setDefaultSortOrder NOTIFY defaultSettingsChanged)
    Q_PROPERTY(bool defaultShowHidden READ defaultShowHidden WRITE setDefaultShowHidden NOTIFY defaultSettingsChanged)
    Q_PROPERTY(bool defaultFoldersFirst READ defaultFoldersFirst WRITE setDefaultFoldersFirst NOTIFY defaultSettingsChanged)
    Q_PROPERTY(bool smartViewEnabled READ smartViewEnabled WRITE setSmartViewEnabled NOTIFY smartViewEnabledChanged)
    Q_PROPERTY(QString folderViewMode READ folderViewMode WRITE setFolderViewMode NOTIFY folderViewModeChanged)
    Q_PROPERTY(bool currentFolderRemembered READ isCurrentFolderRemembered NOTIFY activeStateChanged)
    Q_PROPERTY(bool showFileExtensions READ showFileExtensions WRITE setShowFileExtensions NOTIFY defaultSettingsChanged)
    Q_PROPERTY(bool singleTabOnly READ singleTabOnly WRITE setSingleTabOnly NOTIFY singleTabOnlyChanged)

public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        PathRole,
        IconRole,
        ActiveRole,
        ViewModeRole,
        IdRole,
        IsPluginTabRole,
        IconSourceRole,
        MediaPlayingRole,
    };

    explicit TabModel(QObject* parent = nullptr);
    ~TabModel() override;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return static_cast<int>(m_tabs.size()); }
    [[nodiscard]] int activeIndex() const { return m_activeIndex; }
    [[nodiscard]] int activeTabId() const;
    Q_INVOKABLE void setActiveIndex(int index);
    Q_INVOKABLE int tabIdAt(int index) const;

    [[nodiscard]] FileModel* activeModel() const;
    [[nodiscard]] QString activePath() const;
    [[nodiscard]] QString activeTitle() const;
    [[nodiscard]] bool activeIsPluginTab() const;
    [[nodiscard]] QString activeViewMode() const;
    Q_INVOKABLE void setActiveViewMode(const QString& mode);
    Q_INVOKABLE bool isPluginTabAt(int index) const;
    Q_INVOKABLE void setTabCustomTitle(int tabId, const QString& title);
    Q_INVOKABLE void setTabCustomIcon(int tabId, const QString& icon);
    Q_INVOKABLE void setTabMediaPlaying(int tabId, bool playing);
    Q_INVOKABLE void clearTabOverride(int tabId);
    static bool isPluginUri(const QString& path);

    [[nodiscard]] bool canGoBack() const;
    [[nodiscard]] bool canGoForward() const;
    [[nodiscard]] bool canGoUp() const;
    [[nodiscard]] QVariantList breadcrumbs() const;

    [[nodiscard]] QString defaultViewMode() const { return m_defaultViewMode; }
    void setDefaultViewMode(const QString& mode);

    [[nodiscard]] int defaultSortField() const { return m_defaultSortField; }
    void setDefaultSortField(int field);

    [[nodiscard]] int defaultSortOrder() const { return m_defaultSortOrder; }
    void setDefaultSortOrder(int order);

    [[nodiscard]] bool defaultShowHidden() const { return m_defaultShowHidden; }
    void setDefaultShowHidden(bool v);

    [[nodiscard]] bool defaultFoldersFirst() const { return m_defaultFoldersFirst; }
    void setDefaultFoldersFirst(bool v);

    [[nodiscard]] bool smartViewEnabled() const { return m_smartViewEnabled; }
    void setSmartViewEnabled(bool v);

    [[nodiscard]] QString folderViewMode() const { return m_folderViewMode; }
    void setFolderViewMode(const QString& mode);
    Q_INVOKABLE bool isCurrentFolderRemembered() const;
    Q_INVOKABLE void toggleRememberCurrentFolder();

    [[nodiscard]] bool showFileExtensions() const { return m_showFileExtensions; }
    void setShowFileExtensions(bool v);

    [[nodiscard]] bool singleTabOnly() const { return m_singleTabOnly; }
    void setSingleTabOnly(bool v);

    Q_INVOKABLE void hidePathsInAllTabs(const QStringList& paths);
    Q_INVOKABLE void clearHiddenPathsInAllTabs();

    Q_INVOKABLE int addTab(const QString& path = QString(), bool activate = true);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void moveTab(int fromIndex, int toIndex);
    Q_INVOKABLE void nextTab();
    Q_INVOKABLE void prevTab();
    Q_INVOKABLE void navigate(const QString& path);
    Q_INVOKABLE void navigateWithDirection(const QString& path, int directionHint);
    Q_INVOKABLE void navigateTab(int index, const QString& path);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void goUp(bool revealExited = false);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString pathAt(int index) const;
    Q_INVOKABLE QString viewModeAt(int index) const;
    Q_INVOKABLE void setViewModeAt(int index, const QString& mode);
    Q_INVOKABLE QString titleAt(int index) const;
    Q_INVOKABLE QString iconAt(int index) const;
    Q_INVOKABLE void closeOtherTabs(int keepIndex);
    Q_INVOKABLE void closeTabsToRight(int index);
    Q_INVOKABLE void setTabScrollY(int index, qreal y);
    Q_INVOKABLE qreal tabScrollY(int index) const;
    Q_INVOKABLE QStringList pathCompletions(const QString& input) const;
    Q_INVOKABLE QVariantList exportTabs() const;
    Q_INVOKABLE void restoreTabs(const QVariantList& tabs, int activeIndex);

signals:
    void countChanged();
    void activeTabChanged();
    void activeStateChanged();
    void navigationTriggered(int direction);
    void activePathNavigated(int direction);
    void tabClosed(int tabId);
    void defaultViewModeChanged();
    void defaultSettingsChanged();
    void smartViewEnabledChanged();
    void folderViewModeChanged();
    void singleTabOnlyChanged();
    void viewPreferenceChanged(const QString& mode);
    void sortPreferenceChanged(int field, int order);
    void foldersFirstPreferenceChanged(bool foldersFirst);
    void showHiddenPreferenceChanged(bool showHidden);
    void lastTabCloseRequested();

private:
    struct HistoryEntry {
        QString path;
        qreal scrollY = 0.0;
    };

    struct TabItem {
        int id = 0;
        FileModel* model = nullptr;
        QString path;
        QString title;
        QString customTitle;
        QString icon;
        QString customIcon;
        QString iconSource;
        bool mediaPlaying = false;
        QList<HistoryEntry> backStack;
        QList<HistoryEntry> forwardStack;
        QString viewMode = QStringLiteral("grid");
        qreal scrollY = 0.0;
        bool wasRecentSort = false;
        bool usingRememberedPref = false;
        bool hasSavedPreOverride = false;
        QString preOverrideViewMode = QStringLiteral("grid");
        FileModel::SortField preOverrideSortField = FileModel::SortField::Name;
        FileModel::SortOrder preOverrideSortOrder = FileModel::SortOrder::Ascending;
        bool preOverrideFoldersFirst = true;
        bool preOverrideShowHidden = false;
    };

    static QString normalizeTargetPath(const QString& raw);
    static QString titleForPath(const QString& path);
    static QString iconForPath(const QString& path);
    void connectTabModelSignals(FileModel* model);
    void applyFolderPolicyForTab(int index, const QString& path, bool isNewOrRestored, bool preserveViewMode = false);
    void syncActiveFolderPrefIfNeeded(int index);
    void applyPathToTab(int index, const QString& normalizedPath, bool pushHistory, int directionHint = 999,
        qreal restoreScrollY = 0.0, bool revealExited = false);
    void emitTabDataChanged(int index);

    QList<TabItem> m_tabs;
    QList<int> m_mruTabIds;
    int m_activeIndex = -1;
    int m_nextTabId = 1;
    QString m_defaultViewMode = QStringLiteral("grid");
    int m_defaultSortField = 0;
    int m_defaultSortOrder = 0;
    bool m_defaultShowHidden = false;
    bool m_defaultFoldersFirst = true;
    bool m_smartViewEnabled = false;
    QString m_folderViewMode = QStringLiteral("global");
    bool m_showFileExtensions = true;
    bool m_singleTabOnly = false;
    bool m_suppressPrefSync = false;
};

} // namespace nest::core
