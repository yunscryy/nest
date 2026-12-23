#include "tabmodel.hpp"

#include <qdir.h>
#include <qfileinfo.h>
#include <qstandardpaths.h>
#include <qurl.h>

#include <algorithm>

#include "appcontroller.hpp"
#include "archivehelper.hpp"
#include "i18n.hpp"
#include "pluginmanager.hpp"

namespace nest::core {

TabModel::TabModel(QObject* parent)
    : QAbstractListModel(parent) {
    auto refreshPluginOrLocalizedTitles = [this]() {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (isPluginUri(m_tabs.at(i).path)) {
                const QVariantMap pi = PluginManager::instance()->pageInfo(m_tabs.at(i).path);
                if (m_tabs[i].customTitle.isEmpty())
                    m_tabs[i].title = pi.value(QStringLiteral("title"), QStringLiteral("Plugin")).toString();
                m_tabs[i].icon = pi.value(QStringLiteral("icon"), QStringLiteral("extension")).toString();
                m_tabs[i].iconSource = pi.value(QStringLiteral("iconSource")).toString();
            } else {
                m_tabs[i].title = titleForPath(m_tabs.at(i).path);
            }
            emitTabDataChanged(i);
        }
        emit activeStateChanged();
    };
    connect(I18n::instance(), &I18n::languageChanged, this, refreshPluginOrLocalizedTitles);
    connect(PluginManager::instance(), &PluginManager::pluginsChanged, this, refreshPluginOrLocalizedTitles);
}

TabModel::~TabModel() {
    for (TabItem& t : m_tabs)
        delete t.model;
}

int TabModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid())
        return 0;
    return static_cast<int>(m_tabs.size());
}

QVariant TabModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_tabs.size())
        return {};
    const TabItem& t = m_tabs.at(index.row());
    switch (role) {
    case TitleRole:
        return t.title;
    case PathRole:
        return t.path;
    case IconRole:
        return t.customIcon.isEmpty() ? t.icon : t.customIcon;
    case ActiveRole:
        return index.row() == m_activeIndex;
    case ViewModeRole:
        return t.viewMode;
    case IdRole:
        return t.id;
    case IsPluginTabRole:
        return isPluginUri(t.path);
    case IconSourceRole:
        return t.customIcon.isEmpty() ? t.iconSource : QString();
    case MediaPlayingRole:
        return t.mediaPlaying;
    default:
        return {};
    }
}

QHash<int, QByteArray> TabModel::roleNames() const {
    return {
        { TitleRole, "title" },
        { PathRole, "path" },
        { IconRole, "icon" },
        { ActiveRole, "active" },
        { ViewModeRole, "viewMode" },
        { IdRole, "tabId" },
        { IsPluginTabRole, "isPluginTab" },
        { IconSourceRole, "iconSource" },
        { MediaPlayingRole, "mediaPlaying" },
    };
}

bool TabModel::isPluginUri(const QString& path) {
    return path.startsWith(QLatin1String("plugin://"));
}

QString TabModel::normalizeTargetPath(const QString& raw) {
    QString p = raw.trimmed();
    if (p.isEmpty())
        return QDir::homePath();
    if (isPluginUri(p))
        return p;
    if (p == QLatin1String("trash:///") || p == QLatin1String("trash://"))
        return QStringLiteral("trash:///");
    if (p == QLatin1String("recent:///") || p == QLatin1String("recent://"))
        return QStringLiteral("recent:///");
    if (ArchiveHelper::isArchiveUri(p)) {
        const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(p);
        return parts.valid ? ArchiveHelper::makeArchiveUri(parts.archivePath, parts.innerPath) : p;
    }
    if (p.startsWith(QLatin1String("file://")))
        p = QUrl(p).toLocalFile();
    if (p == QLatin1String("~"))
        return QDir::homePath();
    if (p.startsWith(QLatin1String("~/")))
        p = QDir::homePath() + p.mid(1);
    return QDir::cleanPath(p);
}

QString TabModel::titleForPath(const QString& path) {
    if (isPluginUri(path)) {
        const QVariantMap pi = PluginManager::instance()->pageInfo(path);
        const QString t = pi.value(QStringLiteral("title")).toString();
        return t.isEmpty() ? QStringLiteral("Plugin") : t;
    }
    const auto* t = I18n::instance();
    if (path == QLatin1String("trash:///"))
        return t->tr(QStringLiteral("place_trash"));
    if (path == QLatin1String("recent:///"))
        return t->tr(QStringLiteral("place_recent"));
    if (ArchiveHelper::isArchiveUri(path)) {
        const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(path);
        if (parts.valid) {
            if (!parts.innerPath.isEmpty())
                return parts.innerPath.section(QLatin1Char('/'), -1);
            return QFileInfo(parts.archivePath).fileName();
        }
    }
    if (path == QDir::homePath())
        return t->tr(QStringLiteral("place_home"));
    if (path == QLatin1String("/"))
        return t->tr(QStringLiteral("drive_system"));
    const QFileInfo fi(path);
    const QString name = fi.fileName();
    return name.isEmpty() ? path : name;
}

QString TabModel::iconForPath(const QString& path) {
    if (isPluginUri(path)) {
        const QVariantMap pi = PluginManager::instance()->pageInfo(path);
        const QString ic = pi.value(QStringLiteral("icon")).toString();
        return ic.isEmpty() ? QStringLiteral("extension") : ic;
    }
    if (path == QLatin1String("trash:///"))
        return QStringLiteral("delete");
    if (path == QLatin1String("recent:///"))
        return QStringLiteral("history");
    if (ArchiveHelper::isArchiveUri(path))
        return QStringLiteral("folder_zip");
    if (path == QDir::homePath())
        return QStringLiteral("home");
    if (path == QLatin1String("/"))
        return QStringLiteral("hard_drive");
    return QStringLiteral("folder");
}

static QVariantMap makePrefMap(const QString& viewMode, FileModel::SortField sf, FileModel::SortOrder so,
    bool ff, bool showHidden) {
    return {
        { QStringLiteral("viewMode"), viewMode == QLatin1String("list") ? QStringLiteral("list") : QStringLiteral("grid") },
        { QStringLiteral("sortField"), static_cast<int>(sf) },
        { QStringLiteral("sortOrder"), static_cast<int>(so) },
        { QStringLiteral("foldersFirst"), ff },
        { QStringLiteral("showHidden"), showHidden },
    };
}

void TabModel::connectTabModelSignals(FileModel* model) {
    auto onMetaChanged = [this, model]() {
        if (m_suppressPrefSync)
            return;
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs.at(i).model == model) {
                syncActiveFolderPrefIfNeeded(i);
                break;
            }
        }
    };
    connect(model, &FileModel::sortFieldChanged, this, onMetaChanged);
    connect(model, &FileModel::sortOrderChanged, this, onMetaChanged);
    connect(model, &FileModel::foldersFirstChanged, this, onMetaChanged);
    connect(model, &FileModel::showHiddenChanged, this, onMetaChanged);
}

void TabModel::syncActiveFolderPrefIfNeeded(int index) {
    if (m_suppressPrefSync || index < 0 || index >= m_tabs.size())
        return;
    const TabItem& t = m_tabs.at(index);
    if (!t.model || isPluginUri(t.path))
        return;
    const bool perFolder = (m_folderViewMode == QLatin1String("per_folder"));
    if (perFolder || t.usingRememberedPref) {
        AppController::instance()->setFolderPref(t.path,
            makePrefMap(t.viewMode, t.model->sortField(), t.model->sortOrder(), t.model->foldersFirst(), t.model->showHidden()),
            perFolder);
        return;
    }
    // Global mode (unpinned folder): persist sort/view options so they survive restart.
    if (t.path == QLatin1String("recent:///"))
        return;
    const int sf = std::clamp(static_cast<int>(t.model->sortField()), 0, 3);
    const int so = std::clamp(static_cast<int>(t.model->sortOrder()), 0, 1);
    if (m_defaultSortField != sf || m_defaultSortOrder != so) {
        m_defaultSortField = sf;
        m_defaultSortOrder = so;
        emit sortPreferenceChanged(m_defaultSortField, m_defaultSortOrder);
    }
    if (m_defaultFoldersFirst != t.model->foldersFirst()) {
        m_defaultFoldersFirst = t.model->foldersFirst();
        emit foldersFirstPreferenceChanged(m_defaultFoldersFirst);
    }
    if (m_defaultShowHidden != t.model->showHidden()) {
        m_defaultShowHidden = t.model->showHidden();
        emit showHiddenPreferenceChanged(m_defaultShowHidden);
    }
}

void TabModel::applyFolderPolicyForTab(int index, const QString& path, bool isNewOrRestored, bool preserveViewMode) {
    if (index < 0 || index >= m_tabs.size())
        return;
    TabItem& t = m_tabs[index];
    FileModel* model = t.model;
    if (!model)
        return;
    const bool pluginTab = isPluginUri(path);
    if (pluginTab) {
        if (isNewOrRestored && !preserveViewMode)
            t.viewMode = m_defaultViewMode;
        t.wasRecentSort = false;
        return;
    }

    auto* ctrl = AppController::instance();
    const bool wasRecentSort = t.wasRecentSort;
    const QString prevViewMode = t.viewMode;
    const FileModel::SortField prevField = model->sortField();
    const FileModel::SortOrder prevOrder = model->sortOrder();
    const bool prevFoldersFirst = model->foldersFirst();
    const bool prevShowHidden = model->showHidden();

    auto applyPrefMap = [&](const QVariantMap& pref) {
        m_suppressPrefSync = true;
        if (!preserveViewMode) {
            const QString vm = pref.value(QStringLiteral("viewMode")).toString();
            if (vm == QLatin1String("list") || vm == QLatin1String("grid"))
                t.viewMode = vm;
        }
        const int sf = pref.value(QStringLiteral("sortField"), static_cast<int>(FileModel::SortField::Name)).toInt();
        const int so = pref.value(QStringLiteral("sortOrder"), static_cast<int>(FileModel::SortOrder::Ascending)).toInt();
        model->setSortField(static_cast<FileModel::SortField>(std::clamp(sf, 0, 3)));
        model->setSortOrder(static_cast<FileModel::SortOrder>(std::clamp(so, 0, 1)));
        if (pref.contains(QStringLiteral("foldersFirst")))
            model->setFoldersFirst(pref.value(QStringLiteral("foldersFirst"), m_defaultFoldersFirst).toBool());
        if (pref.contains(QStringLiteral("showHidden")))
            model->setShowHidden(pref.value(QStringLiteral("showHidden"), m_defaultShowHidden).toBool());
        m_suppressPrefSync = false;
    };

    if (m_folderViewMode == QLatin1String("per_folder")) {
        t.usingRememberedPref = false;
        t.hasSavedPreOverride = false;
        t.wasRecentSort = false;
        if (ctrl->hasFolderPref(path, true)) {
            applyPrefMap(ctrl->folderPref(path, true));
        } else {
            m_suppressPrefSync = true;
            if (!preserveViewMode)
                t.viewMode = m_defaultViewMode;
            model->setSortField(FileModel::SortField::Name);
            model->setSortOrder(FileModel::SortOrder::Ascending);
            model->setFoldersFirst(m_defaultFoldersFirst);
            model->setShowHidden(m_defaultShowHidden);
            m_suppressPrefSync = false;
        }
        return;
    }

    // "global" mode
    if (ctrl->hasFolderPref(path, false)) {
        if (!t.hasSavedPreOverride) {
            t.hasSavedPreOverride = true;
            t.preOverrideViewMode = isNewOrRestored ? m_defaultViewMode : prevViewMode;
            t.preOverrideSortField = isNewOrRestored ? static_cast<FileModel::SortField>(m_defaultSortField) : prevField;
            t.preOverrideSortOrder = isNewOrRestored ? static_cast<FileModel::SortOrder>(m_defaultSortOrder) : prevOrder;
            t.preOverrideFoldersFirst = isNewOrRestored ? m_defaultFoldersFirst : prevFoldersFirst;
            t.preOverrideShowHidden = isNewOrRestored ? m_defaultShowHidden : prevShowHidden;
        }
        t.usingRememberedPref = true;
        t.wasRecentSort = false;
        applyPrefMap(ctrl->folderPref(path, false));
        return;
    }

    if (t.usingRememberedPref && t.hasSavedPreOverride) {
        m_suppressPrefSync = true;
        if (!preserveViewMode)
            t.viewMode = t.preOverrideViewMode;
        model->setSortField(t.preOverrideSortField);
        model->setSortOrder(t.preOverrideSortOrder);
        model->setFoldersFirst(t.preOverrideFoldersFirst);
        model->setShowHidden(t.preOverrideShowHidden);
        m_suppressPrefSync = false;
        t.usingRememberedPref = false;
        t.hasSavedPreOverride = false;
    } else if (isNewOrRestored) {
        m_suppressPrefSync = true;
        if (!preserveViewMode)
            t.viewMode = m_defaultViewMode;
        model->setSortField(static_cast<FileModel::SortField>(m_defaultSortField));
        model->setSortOrder(static_cast<FileModel::SortOrder>(m_defaultSortOrder));
        model->setFoldersFirst(m_defaultFoldersFirst);
        model->setShowHidden(m_defaultShowHidden);
        m_suppressPrefSync = false;
        t.usingRememberedPref = false;
        t.hasSavedPreOverride = false;
    }

    const bool enteringRecent = (path == QLatin1String("recent:///"));
    if (wasRecentSort && !enteringRecent) {
        m_suppressPrefSync = true;
        model->setSortField(static_cast<FileModel::SortField>(m_defaultSortField));
        model->setSortOrder(static_cast<FileModel::SortOrder>(m_defaultSortOrder));
        m_suppressPrefSync = false;
    }
    t.wasRecentSort = enteringRecent;
}

int TabModel::addTab(const QString& path, bool activate) {
    const QString target = normalizeTargetPath(path);
    if (m_singleTabOnly && !m_tabs.isEmpty()) {
        const int idx = (m_activeIndex >= 0 && m_activeIndex < m_tabs.size()) ? m_activeIndex : 0;
        navigateTab(idx, target);
        return idx;
    }
    const int newIdx = static_cast<int>(m_tabs.size());

    auto* model = new FileModel(this);
    model->setSortField(static_cast<FileModel::SortField>(m_defaultSortField));
    model->setSortOrder(static_cast<FileModel::SortOrder>(m_defaultSortOrder));
    model->setShowHidden(m_defaultShowHidden);
    model->setFoldersFirst(m_defaultFoldersFirst);
    model->setShowFileExtensions(m_showFileExtensions);
    connectTabModelSignals(model);

    TabItem item;
    item.id = m_nextTabId++;
    item.model = model;
    item.path = target;
    item.title = titleForPath(target);
    item.icon = iconForPath(target);
    const bool pluginTab = isPluginUri(target);
    if (pluginTab) {
        const QVariantMap pi = PluginManager::instance()->pageInfo(target);
        item.iconSource = pi.value(QStringLiteral("iconSource")).toString();
    }

    beginInsertRows(QModelIndex(), newIdx, newIdx);
    m_tabs.append(item);
    applyFolderPolicyForTab(newIdx, target, true, false);
    if (!pluginTab)
        model->setPath(target);
    endInsertRows();
    emit countChanged();

    if (activate || m_activeIndex < 0)
        setActiveIndex(newIdx);

    return newIdx;
}

void TabModel::closeTab(int index) {
    if (index < 0 || index >= m_tabs.size())
        return;

    if (m_tabs.size() == 1) {
        emit lastTabCloseRequested();
        return;
    }

    const int oldActive = m_activeIndex;
    const int closedId = m_tabs[index].id;
    m_mruTabIds.removeAll(closedId);
    beginRemoveRows(QModelIndex(), index, index);
    delete m_tabs[index].model;
    m_tabs.removeAt(index);
    endRemoveRows();
    emit tabClosed(closedId);
    emit countChanged();

    int nextActive = oldActive;
    if (index < oldActive) {
        nextActive = oldActive - 1;
    } else if (index == oldActive) {
        int mruIdx = -1;
        for (int i = static_cast<int>(m_mruTabIds.size()) - 1; i >= 0; --i) {
            const int candidateId = m_mruTabIds.at(i);
            for (int t = 0; t < m_tabs.size(); ++t) {
                if (m_tabs.at(t).id == candidateId) {
                    mruIdx = t;
                    break;
                }
            }
            if (mruIdx >= 0)
                break;
        }
        nextActive = (mruIdx >= 0) ? mruIdx : std::min(index, static_cast<int>(m_tabs.size()) - 1);
    }

    const bool activeTabWasClosed = (index == oldActive);
    m_activeIndex = -1;
    setActiveIndex(nextActive);
    if (activeTabWasClosed)
        emit navigationTriggered(0);
}

void TabModel::moveTab(int fromIndex, int toIndex) {
    const int n = static_cast<int>(m_tabs.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex)
        return;

    const int destRow = (toIndex > fromIndex) ? (toIndex + 1) : toIndex;
    beginMoveRows(QModelIndex(), fromIndex, fromIndex, QModelIndex(), destRow);
    m_tabs.move(fromIndex, toIndex);
    int nextActive = m_activeIndex;
    if (m_activeIndex == fromIndex)
        nextActive = toIndex;
    else if (fromIndex < m_activeIndex && toIndex >= m_activeIndex)
        nextActive = m_activeIndex - 1;
    else if (fromIndex > m_activeIndex && toIndex <= m_activeIndex)
        nextActive = m_activeIndex + 1;
    const bool activeChanged = (nextActive != m_activeIndex);
    m_activeIndex = nextActive;
    endMoveRows();

    if (activeChanged) {
        emit activeTabChanged();
        emit activeStateChanged();
    }
}

void TabModel::setActiveIndex(int index) {
    if (index < 0 || index >= m_tabs.size() || index == m_activeIndex)
        return;

    const int prev = m_activeIndex;
    m_activeIndex = index;
    const int activeId = m_tabs.at(m_activeIndex).id;
    m_mruTabIds.removeAll(activeId);
    m_mruTabIds.append(activeId);
    if (prev >= 0 && prev < m_tabs.size())
        emitTabDataChanged(prev);
    emitTabDataChanged(m_activeIndex);
    emit activeTabChanged();
    emit activeStateChanged();
    if (prev >= 0)
        emit navigationTriggered(index > prev ? 1 : -1);
}

void TabModel::nextTab() {
    if (m_tabs.size() <= 1)
        return;
    setActiveIndex((m_activeIndex + 1) % static_cast<int>(m_tabs.size()));
}

void TabModel::prevTab() {
    if (m_tabs.size() <= 1)
        return;
    setActiveIndex((m_activeIndex - 1 + static_cast<int>(m_tabs.size())) % static_cast<int>(m_tabs.size()));
}

void TabModel::emitTabDataChanged(int index) {
    if (index < 0 || index >= m_tabs.size())
        return;
    const QModelIndex mi = this->index(index, 0);
    emit dataChanged(mi, mi);
}

int TabModel::activeTabId() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return 0;
    return m_tabs.at(m_activeIndex).id;
}

int TabModel::tabIdAt(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return 0;
    return m_tabs.at(index).id;
}

FileModel* TabModel::activeModel() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return nullptr;
    return m_tabs.at(m_activeIndex).model;
}

QString TabModel::activePath() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return {};
    return m_tabs.at(m_activeIndex).path;
}

QString TabModel::activeTitle() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return QStringLiteral("nest");
    return m_tabs.at(m_activeIndex).title;
}

bool TabModel::activeIsPluginTab() const {
    return isPluginTabAt(m_activeIndex);
}

bool TabModel::isPluginTabAt(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return false;
    return isPluginUri(m_tabs.at(index).path);
}

void TabModel::setTabCustomTitle(int tabId, const QString& title) {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id == tabId) {
            const QString clean = title.trimmed();
            m_tabs[i].customTitle = clean;
            m_tabs[i].title = clean.isEmpty() ? titleForPath(m_tabs.at(i).path) : clean;
            emitTabDataChanged(i);
            if (i == m_activeIndex)
                emit activeStateChanged();
            break;
        }
    }
}

void TabModel::setTabCustomIcon(int tabId, const QString& icon) {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id == tabId) {
            const QString clean = icon.trimmed();
            if (m_tabs[i].customIcon == clean)
                break;
            m_tabs[i].customIcon = clean;
            emitTabDataChanged(i);
            if (i == m_activeIndex)
                emit activeStateChanged();
            break;
        }
    }
}

void TabModel::setTabMediaPlaying(int tabId, bool playing) {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id == tabId) {
            if (m_tabs[i].mediaPlaying == playing)
                break;
            m_tabs[i].mediaPlaying = playing;
            emitTabDataChanged(i);
            break;
        }
    }
}

void TabModel::clearTabOverride(int tabId) {
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id == tabId) {
            m_tabs[i].customTitle.clear();
            m_tabs[i].customIcon.clear();
            m_tabs[i].title = titleForPath(m_tabs.at(i).path);
            emitTabDataChanged(i);
            if (i == m_activeIndex)
                emit activeStateChanged();
            break;
        }
    }
}

QString TabModel::activeViewMode() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return m_defaultViewMode;
    return m_tabs.at(m_activeIndex).viewMode;
}

void TabModel::setActiveViewMode(const QString& mode) {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return;
    const QString norm = (mode == QLatin1String("list")) ? QStringLiteral("list") : QStringLiteral("grid");
    TabItem& tab = m_tabs[m_activeIndex];

    if (m_folderViewMode == QLatin1String("global") && !tab.usingRememberedPref) {
        setDefaultViewMode(norm);
        emit viewPreferenceChanged(norm);
    }

    if (tab.viewMode != norm) {
        tab.viewMode = norm;
        emitTabDataChanged(m_activeIndex);
        emit activeStateChanged();
    }
    syncActiveFolderPrefIfNeeded(m_activeIndex);
}

void TabModel::setDefaultViewMode(const QString& mode) {
    const QString norm = (mode == QLatin1String("list")) ? QStringLiteral("list") : QStringLiteral("grid");
    if (m_defaultViewMode == norm)
        return;
    m_defaultViewMode = norm;
    emit defaultViewModeChanged();
}

void TabModel::setDefaultSortField(int field) {
    const int norm = std::clamp(field, 0, 3);
    if (m_defaultSortField == norm)
        return;
    m_defaultSortField = norm;
    if (m_folderViewMode == QLatin1String("global")) {
        m_suppressPrefSync = true;
        for (const TabItem& t : std::as_const(m_tabs)) {
            if (t.model && !t.usingRememberedPref && t.path != QLatin1String("recent:///"))
                t.model->setSortField(static_cast<FileModel::SortField>(norm));
        }
        m_suppressPrefSync = false;
    }
    emit defaultSettingsChanged();
}

void TabModel::setDefaultSortOrder(int order) {
    const int norm = std::clamp(order, 0, 1);
    if (m_defaultSortOrder == norm)
        return;
    m_defaultSortOrder = norm;
    if (m_folderViewMode == QLatin1String("global")) {
        m_suppressPrefSync = true;
        for (const TabItem& t : std::as_const(m_tabs)) {
            if (t.model && !t.usingRememberedPref && t.path != QLatin1String("recent:///"))
                t.model->setSortOrder(static_cast<FileModel::SortOrder>(norm));
        }
        m_suppressPrefSync = false;
    }
    emit defaultSettingsChanged();
}

void TabModel::setDefaultShowHidden(bool v) {
    if (m_defaultShowHidden == v)
        return;
    m_defaultShowHidden = v;
    if (m_folderViewMode == QLatin1String("global")) {
        m_suppressPrefSync = true;
        for (const TabItem& t : std::as_const(m_tabs)) {
            if (t.model && !t.usingRememberedPref)
                t.model->setShowHidden(v);
        }
        m_suppressPrefSync = false;
    }
    emit defaultSettingsChanged();
}

void TabModel::setDefaultFoldersFirst(bool v) {
    if (m_defaultFoldersFirst == v)
        return;
    m_defaultFoldersFirst = v;
    if (m_folderViewMode == QLatin1String("global")) {
        m_suppressPrefSync = true;
        for (const TabItem& t : std::as_const(m_tabs)) {
            if (t.model && !t.usingRememberedPref)
                t.model->setFoldersFirst(v);
        }
        m_suppressPrefSync = false;
    }
    emit defaultSettingsChanged();
}

void TabModel::setSmartViewEnabled(bool v) {
    Q_UNUSED(v)
    setFolderViewMode(QStringLiteral("global"));
}

void TabModel::setFolderViewMode(const QString& mode) {
    const QString clean = mode.trimmed().toLower();
    const QString norm = (clean == QLatin1String("per_folder")) ? QStringLiteral("per_folder") : QStringLiteral("global");
    if (m_folderViewMode == norm && !m_smartViewEnabled)
        return;

    m_folderViewMode = norm;
    m_smartViewEnabled = false;

    const bool switchingToGlobal = (norm == QLatin1String("global"));
    for (int i = 0; i < m_tabs.size(); ++i) {
        const QString p = m_tabs.at(i).path;
        applyFolderPolicyForTab(i, p, switchingToGlobal, false);
        emitTabDataChanged(i);
    }
    emit folderViewModeChanged();
    emit smartViewEnabledChanged();
    emit activeStateChanged();
}

bool TabModel::isCurrentFolderRemembered() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return false;
    if (m_folderViewMode != QLatin1String("global"))
        return false;
    const QString p = m_tabs.at(m_activeIndex).path;
    if (isPluginUri(p) || p == QLatin1String("trash:///") || p == QLatin1String("recent:///"))
        return false;
    return AppController::instance()->hasFolderPref(p, false);
}

void TabModel::toggleRememberCurrentFolder() {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size() || m_folderViewMode != QLatin1String("global"))
        return;
    TabItem& t = m_tabs[m_activeIndex];
    if (!t.model || isPluginUri(t.path) || t.path == QLatin1String("trash:///") || t.path == QLatin1String("recent:///"))
        return;

    auto* ctrl = AppController::instance();
    if (ctrl->hasFolderPref(t.path, false)) {
        ctrl->removeFolderPref(t.path, false);
        t.usingRememberedPref = false;
        if (t.hasSavedPreOverride) {
            m_suppressPrefSync = true;
            t.viewMode = t.preOverrideViewMode;
            t.model->setSortField(t.preOverrideSortField);
            t.model->setSortOrder(t.preOverrideSortOrder);
            t.model->setFoldersFirst(t.preOverrideFoldersFirst);
            t.model->setShowHidden(t.preOverrideShowHidden);
            m_suppressPrefSync = false;
            t.hasSavedPreOverride = false;
            emitTabDataChanged(m_activeIndex);
        }
    } else {
        if (!t.hasSavedPreOverride) {
            t.hasSavedPreOverride = true;
            t.preOverrideViewMode = t.viewMode;
            t.preOverrideSortField = t.model->sortField();
            t.preOverrideSortOrder = t.model->sortOrder();
            t.preOverrideFoldersFirst = t.model->foldersFirst();
            t.preOverrideShowHidden = t.model->showHidden();
        }
        t.usingRememberedPref = true;
        ctrl->setFolderPref(t.path,
            makePrefMap(t.viewMode, t.model->sortField(), t.model->sortOrder(), t.model->foldersFirst(), t.model->showHidden()),
            false);
    }
    emit activeStateChanged();
}

void TabModel::setShowFileExtensions(bool v) {
    if (m_showFileExtensions == v)
        return;
    m_showFileExtensions = v;
    for (TabItem& t : m_tabs) {
        if (t.model)
            t.model->setShowFileExtensions(v);
    }
    emit defaultSettingsChanged();
}

void TabModel::setSingleTabOnly(bool v) {
    if (m_singleTabOnly == v)
        return;
    m_singleTabOnly = v;
    if (m_singleTabOnly && m_tabs.size() > 1) {
        const int keep = (m_activeIndex >= 0 && m_activeIndex < m_tabs.size()) ? m_activeIndex : 0;
        closeOtherTabs(keep);
    }
    emit singleTabOnlyChanged();
}

void TabModel::hidePathsInAllTabs(const QStringList& paths) {
    for (TabItem& t : m_tabs) {
        if (t.model)
            t.model->hidePaths(paths);
    }
}

void TabModel::clearHiddenPathsInAllTabs() {
    for (TabItem& t : m_tabs) {
        if (t.model)
            t.model->clearHiddenPaths();
    }
}

void TabModel::applyPathToTab(int index, const QString& normalizedPath, bool pushHistory, int directionHint,
    qreal restoreScrollY, bool revealExited) {
    if (index < 0 || index >= m_tabs.size())
        return;

    TabItem& t = m_tabs[index];
    if (t.path == normalizedPath)
        return;

    const QString oldPath = t.path;
    int dir = directionHint;
    if (dir == 999) {
        const bool oldArc = ArchiveHelper::isArchiveUri(oldPath);
        const bool newArc = ArchiveHelper::isArchiveUri(normalizedPath);
        if (newArc && !oldArc) {
            dir = 1;
        } else if (oldArc && !newArc) {
            dir = -1;
        } else if (oldArc && newArc) {
            const auto a1 = ArchiveHelper::parseArchiveUri(oldPath);
            const auto a2 = ArchiveHelper::parseArchiveUri(normalizedPath);
            if (a1.archivePath == a2.archivePath) {
                if (a2.innerPath.size() > a1.innerPath.size())
                    dir = 1;
                else if (a2.innerPath.size() < a1.innerPath.size())
                    dir = -1;
                else
                    dir = 0;
            } else {
                dir = 0;
            }
        } else if (!oldPath.isEmpty() &&
                   (normalizedPath.startsWith(oldPath + QLatin1Char('/')) ||
                    (oldPath == QLatin1String("/") && normalizedPath != QLatin1String("/") &&
                     normalizedPath != QLatin1String("trash:///") && normalizedPath != QLatin1String("recent:///")))) {
            dir = 1;
        } else if (!normalizedPath.isEmpty() &&
                   (oldPath.startsWith(normalizedPath + QLatin1Char('/')) ||
                    (normalizedPath == QLatin1String("/") && oldPath != QLatin1String("/") &&
                     oldPath != QLatin1String("trash:///") && oldPath != QLatin1String("recent:///")))) {
            dir = -1;
        } else {
            dir = 0;
        }
    }

    if (pushHistory && !t.path.isEmpty()) {
        t.backStack.append(HistoryEntry{ t.path, t.model ? t.model->savedScrollY() : 0.0 });
        if (t.backStack.size() > 64)
            t.backStack.removeFirst();
        t.forwardStack.clear();
    }

    t.path = normalizedPath;
    t.customTitle.clear();
    t.customIcon.clear();
    t.mediaPlaying = false;
    t.title = titleForPath(normalizedPath);
    t.icon = iconForPath(normalizedPath);
    const bool pluginTab = isPluginUri(normalizedPath);
    if (pluginTab) {
        const QVariantMap pi = PluginManager::instance()->pageInfo(normalizedPath);
        t.iconSource = pi.value(QStringLiteral("iconSource")).toString();
    } else {
        t.iconSource.clear();
    }
    t.scrollY = std::max<qreal>(0.0, restoreScrollY);

    QString revealTarget;
    if (revealExited && !oldPath.isEmpty() && oldPath != normalizedPath) {
        const bool oldArc = ArchiveHelper::isArchiveUri(oldPath);
        const bool newArc = ArchiveHelper::isArchiveUri(normalizedPath);
        if (oldArc && !newArc) {
            const auto aOld = ArchiveHelper::parseArchiveUri(oldPath);
            if (aOld.valid) {
                if (QFileInfo(aOld.archivePath).absolutePath() == normalizedPath) {
                    revealTarget = aOld.archivePath;
                } else if (normalizedPath == QLatin1String("/") && aOld.archivePath.startsWith(QLatin1Char('/'))) {
                    const QString seg = aOld.archivePath.mid(1).section(QLatin1Char('/'), 0, 0);
                    if (!seg.isEmpty())
                        revealTarget = QLatin1Char('/') + seg;
                } else if (aOld.archivePath.startsWith(normalizedPath + QLatin1Char('/'))) {
                    const QString seg = aOld.archivePath.mid(normalizedPath.size() + 1).section(QLatin1Char('/'), 0, 0);
                    if (!seg.isEmpty())
                        revealTarget = normalizedPath + QLatin1Char('/') + seg;
                }
            }
        } else if (oldArc && newArc) {
            const auto aOld = ArchiveHelper::parseArchiveUri(oldPath);
            const auto aNew = ArchiveHelper::parseArchiveUri(normalizedPath);
            if (aOld.valid && aNew.valid && aOld.archivePath == aNew.archivePath) {
                if (aNew.innerPath.isEmpty() && !aOld.innerPath.isEmpty()) {
                    const QString seg = aOld.innerPath.section(QLatin1Char('/'), 0, 0);
                    if (!seg.isEmpty())
                        revealTarget = ArchiveHelper::makeArchiveUri(aNew.archivePath, seg);
                } else if (!aNew.innerPath.isEmpty() && aOld.innerPath.startsWith(aNew.innerPath + QLatin1Char('/'))) {
                    const QString seg = aOld.innerPath.mid(aNew.innerPath.size() + 1).section(QLatin1Char('/'), 0, 0);
                    if (!seg.isEmpty())
                        revealTarget = ArchiveHelper::makeArchiveUri(aNew.archivePath, aNew.innerPath + QLatin1Char('/') + seg);
                }
            }
        } else if (!oldArc && !newArc && !oldPath.endsWith(QLatin1String(":///"))) {
            if (normalizedPath == QLatin1String("/") && oldPath != QLatin1String("/") && oldPath.startsWith(QLatin1Char('/'))) {
                const QString seg = oldPath.mid(1).section(QLatin1Char('/'), 0, 0);
                if (!seg.isEmpty())
                    revealTarget = QLatin1Char('/') + seg;
            } else if (!normalizedPath.endsWith(QLatin1String(":///")) && oldPath.startsWith(normalizedPath + QLatin1Char('/'))) {
                const QString seg = oldPath.mid(normalizedPath.size() + 1).section(QLatin1Char('/'), 0, 0);
                if (!seg.isEmpty())
                    revealTarget = normalizedPath + QLatin1Char('/') + seg;
            }
        }
    }
    if (!revealTarget.isEmpty()) {
        t.model->setPendingScrollPath(revealTarget);
        t.model->selectPathsWhenLoaded({ revealTarget });
    } else {
        t.model->clearPendingScrollPath();
    }

    applyFolderPolicyForTab(index, normalizedPath, false, false);
    if (!pluginTab) {
        t.model->setPath(normalizedPath);
        if (restoreScrollY > 0.0 && !revealExited)
            t.model->setSavedScrollY(restoreScrollY);
    }

    emitTabDataChanged(index);
    if (index == m_activeIndex) {
        emit activeStateChanged();
        emit navigationTriggered(dir);
        emit activePathNavigated(dir);
    }
}

void TabModel::navigate(const QString& path) {
    if (m_activeIndex < 0) {
        addTab(path, true);
        return;
    }
    navigateTab(m_activeIndex, path);
}

void TabModel::navigateWithDirection(const QString& path, int directionHint) {
    if (m_activeIndex < 0) {
        addTab(path, true);
        return;
    }
    const QString norm = normalizeTargetPath(path);
    applyPathToTab(m_activeIndex, norm, true, directionHint);
}

void TabModel::navigateTab(int index, const QString& path) {
    const QString norm = normalizeTargetPath(path);
    applyPathToTab(index, norm, true);
}

bool TabModel::canGoBack() const {
    return m_activeIndex >= 0 && m_activeIndex < m_tabs.size() && !m_tabs.at(m_activeIndex).backStack.isEmpty();
}

bool TabModel::canGoForward() const {
    return m_activeIndex >= 0 && m_activeIndex < m_tabs.size() && !m_tabs.at(m_activeIndex).forwardStack.isEmpty();
}

bool TabModel::canGoUp() const {
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return false;
    const QString& p = m_tabs.at(m_activeIndex).path;
    if (isPluginUri(p))
        return false;
    if (ArchiveHelper::isArchiveUri(p))
        return true;
    return p != QLatin1String("/") && p != QLatin1String("trash:///") && p != QLatin1String("recent:///");
}

void TabModel::goBack() {
    if (!canGoBack())
        return;
    TabItem& t = m_tabs[m_activeIndex];
    t.forwardStack.append(HistoryEntry{ t.path, t.model ? t.model->savedScrollY() : 0.0 });
    const HistoryEntry prev = t.backStack.takeLast();
    applyPathToTab(m_activeIndex, prev.path, false, -1, prev.scrollY);
}

void TabModel::goForward() {
    if (!canGoForward())
        return;
    TabItem& t = m_tabs[m_activeIndex];
    t.backStack.append(HistoryEntry{ t.path, t.model ? t.model->savedScrollY() : 0.0 });
    const HistoryEntry next = t.forwardStack.takeLast();
    applyPathToTab(m_activeIndex, next.path, false, 1, next.scrollY);
}

void TabModel::goUp(bool revealExited) {
    if (!canGoUp())
        return;
    const QString& cur = m_tabs.at(m_activeIndex).path;
    if (ArchiveHelper::isArchiveUri(cur)) {
        const QString parent = ArchiveHelper::parentUriOfArchive(cur);
        if (!parent.isEmpty())
            applyPathToTab(m_activeIndex, normalizeTargetPath(parent), true, -1, 0.0, revealExited);
        return;
    }
    QDir d(cur);
    if (d.cdUp())
        applyPathToTab(m_activeIndex, normalizeTargetPath(d.absolutePath()), true, -1, 0.0, revealExited);
}

void TabModel::refresh() {
    if (auto* m = activeModel())
        m->refresh();
}

QString TabModel::pathAt(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return {};
    return m_tabs.at(index).path;
}

QString TabModel::viewModeAt(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return m_defaultViewMode;
    return m_tabs.at(index).viewMode;
}

void TabModel::setViewModeAt(int index, const QString& mode) {
    if (index < 0 || index >= m_tabs.size())
        return;
    const QString norm = (mode == QLatin1String("list")) ? QStringLiteral("list") : QStringLiteral("grid");
    TabItem& tab = m_tabs[index];
    if (tab.viewMode == norm)
        return;
    tab.viewMode = norm;
    emitTabDataChanged(index);
    if (index == m_activeIndex)
        emit activeStateChanged();
    syncActiveFolderPrefIfNeeded(index);
}

QString TabModel::titleAt(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return {};
    return m_tabs.at(index).title;
}

QString TabModel::iconAt(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return QStringLiteral("folder");
    return m_tabs.at(index).icon;
}

void TabModel::closeOtherTabs(int keepIndex) {
    if (keepIndex < 0 || keepIndex >= m_tabs.size() || m_tabs.size() <= 1)
        return;
    for (int i = static_cast<int>(m_tabs.size()) - 1; i >= 0; --i) {
        if (i != keepIndex)
            closeTab(i);
    }
}

void TabModel::closeTabsToRight(int index) {
    if (index < 0 || index >= m_tabs.size() - 1)
        return;
    for (int i = static_cast<int>(m_tabs.size()) - 1; i > index; --i)
        closeTab(i);
}

void TabModel::setTabScrollY(int index, qreal y) {
    if (index < 0 || index >= m_tabs.size())
        return;
    m_tabs[index].scrollY = y;
}

qreal TabModel::tabScrollY(int index) const {
    if (index < 0 || index >= m_tabs.size())
        return 0.0;
    return m_tabs.at(index).scrollY;
}

QVariantList TabModel::breadcrumbs() const {
    QVariantList list;
    if (m_activeIndex < 0 || m_activeIndex >= m_tabs.size())
        return list;

    const QString path = m_tabs.at(m_activeIndex).path;
    const auto* t = I18n::instance();
    auto makeCrumb = [](const QString& label, const QString& cPath, bool isHome, bool isTrash,
                         bool isRecent, bool isArchive, bool isRoot,
                         const QString& icon = QString(), bool isSpecial = false) -> QVariantMap {
        return {
            { QStringLiteral("label"), label },
            { QStringLiteral("path"), cPath },
            { QStringLiteral("isHome"), isHome },
            { QStringLiteral("isTrash"), isTrash },
            { QStringLiteral("isRecent"), isRecent },
            { QStringLiteral("isArchive"), isArchive },
            { QStringLiteral("isRoot"), isRoot },
            { QStringLiteral("icon"), icon },
            { QStringLiteral("isSpecial"), isSpecial },
        };
    };

    if (path == QLatin1String("trash:///")) {
        list.append(makeCrumb(t->tr(QStringLiteral("place_trash")), QStringLiteral("trash:///"),
            false, true, false, false, false, QStringLiteral("delete"), true));
        return list;
    }
    if (path == QLatin1String("recent:///")) {
        list.append(makeCrumb(t->tr(QStringLiteral("place_recent")), QStringLiteral("recent:///"),
            false, false, true, false, false, QStringLiteral("history"), true));
        return list;
    }

    auto specialIconForDir = [](const QString& dirPath) -> QString {
        const QString ic = iconForPath(dirPath);
        if (ic != QLatin1String("folder") && ic != QLatin1String("hard_drive")
            && ic != QLatin1String("folder_zip") && ic != QLatin1String("delete")
            && ic != QLatin1String("history")) {
            return ic;
        }
        return {};
    };

    auto appendLocalCrumbs = [&](const QString& localDir) {
        const QString home = QDir::homePath();
        if (localDir == home || localDir.startsWith(home + QLatin1Char('/'))) {
            list.append(makeCrumb(t->tr(QStringLiteral("place_home")), home, true, false, false, false, false,
                QStringLiteral("home"), true));
            const QString rel = localDir.mid(home.size());
            const QStringList parts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            QString acc = home;
            for (const QString& part : parts) {
                acc += QLatin1Char('/') + part;
                const QString spIcon = specialIconForDir(acc);
                list.append(makeCrumb(part, acc, false, false, false, false, false, spIcon, !spIcon.isEmpty()));
            }
            return;
        }
        list.append(makeCrumb(QStringLiteral("/"), QStringLiteral("/"), false, false, false, false, true,
            QStringLiteral("hard_drive"), false));
        const QStringList parts = localDir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString acc;
        for (const QString& part : parts) {
            acc += QLatin1Char('/') + part;
            const QString spIcon = specialIconForDir(acc);
            list.append(makeCrumb(part, acc, false, false, false, false, false, spIcon, !spIcon.isEmpty()));
        }
    };

    if (ArchiveHelper::isArchiveUri(path)) {
        const ArchiveUriParts parts = ArchiveHelper::parseArchiveUri(path);
        if (parts.valid) {
            const QFileInfo afi(parts.archivePath);
            appendLocalCrumbs(afi.absolutePath());
            list.append(makeCrumb(afi.fileName(), ArchiveHelper::makeArchiveUri(parts.archivePath),
                false, false, false, true, false, QStringLiteral("folder_zip"), false));
            const QStringList innerSegs = parts.innerPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            QString accInner;
            for (const QString& seg : innerSegs) {
                accInner = accInner.isEmpty() ? seg : (accInner + QLatin1Char('/') + seg);
                list.append(makeCrumb(seg, ArchiveHelper::makeArchiveUri(parts.archivePath, accInner),
                    false, false, false, false, false));
            }
            return list;
        }
    }

    appendLocalCrumbs(path);
    return list;
}

QVariantList TabModel::exportTabs() const {
    QVariantList out;
    out.reserve(m_tabs.size());
    for (const TabItem& t : m_tabs) {
        out.append(QVariantMap{
            { QStringLiteral("path"), t.path },
            { QStringLiteral("viewMode"), t.viewMode },
        });
    }
    return out;
}

void TabModel::restoreTabs(const QVariantList& tabs, int activeIndex) {
    struct ValidSpec {
        QString path;
        QString viewMode;
    };
    QList<ValidSpec> specs;
    specs.reserve(tabs.size());

    for (const QVariant& v : tabs) {
        const QVariantMap m = v.toMap();
        const QString target = normalizeTargetPath(m.value(QStringLiteral("path")).toString());
        bool valid = false;
        if (target == QLatin1String("trash:///") || target == QLatin1String("recent:///")) {
            valid = true;
        } else if (isPluginUri(target)) {
            valid = PluginManager::instance()->pageInfo(target).value(QStringLiteral("valid")).toBool();
        } else if (ArchiveHelper::isArchiveUri(target)) {
            const auto parts = ArchiveHelper::parseArchiveUri(target);
            valid = parts.valid && QFileInfo::exists(parts.archivePath);
        } else {
            const QFileInfo fi(target);
            valid = fi.exists() && fi.isDir();
        }
        if (valid) {
            const QString vmRaw = m.value(QStringLiteral("viewMode")).toString();
            const QString vm = (vmRaw == QLatin1String("list") || vmRaw == QLatin1String("grid"))
                                   ? vmRaw
                                   : m_defaultViewMode;
            specs.append({ target, vm });
        }
    }

    if (specs.isEmpty()) {
        beginResetModel();
        for (TabItem& t : m_tabs)
            delete t.model;
        m_tabs.clear();
        m_activeIndex = -1;
        endResetModel();
        addTab(QDir::homePath(), true);
        return;
    }

    beginResetModel();
    for (TabItem& t : m_tabs)
        delete t.model;
    m_tabs.clear();
    m_mruTabIds.clear();
    m_activeIndex = -1;

    if (m_singleTabOnly && specs.size() > 1) {
        const int keepIdx = std::clamp(activeIndex, 0, static_cast<int>(specs.size()) - 1);
        specs = { specs.at(keepIdx) };
        activeIndex = 0;
    }

    for (const ValidSpec& spec : specs) {
        auto* model = new FileModel(this);
        model->setSortField(static_cast<FileModel::SortField>(m_defaultSortField));
        model->setSortOrder(static_cast<FileModel::SortOrder>(m_defaultSortOrder));
        model->setShowHidden(m_defaultShowHidden);
        model->setFoldersFirst(m_defaultFoldersFirst);
        model->setShowFileExtensions(m_showFileExtensions);
        connectTabModelSignals(model);

        TabItem item;
        item.id = m_nextTabId++;
        item.model = model;
        item.path = spec.path;
        item.title = titleForPath(spec.path);
        item.icon = iconForPath(spec.path);
        item.viewMode = spec.viewMode;
        const bool pluginTab = isPluginUri(spec.path);
        if (pluginTab)
            item.iconSource = PluginManager::instance()->pageInfo(spec.path).value(QStringLiteral("iconSource")).toString();
        const int idx = static_cast<int>(m_tabs.size());
        m_tabs.append(item);
        applyFolderPolicyForTab(idx, spec.path, true, true);
        if (!pluginTab)
            model->setPath(spec.path);
    }

    m_activeIndex = std::clamp(activeIndex, 0, static_cast<int>(m_tabs.size()) - 1);
    endResetModel();

    emit countChanged();
    emit activeTabChanged();
    emit activeStateChanged();
}

QStringList TabModel::pathCompletions(const QString& input) const {
    QString raw = input;
    if (raw.startsWith(QLatin1String("~/")))
        raw = QDir::homePath() + raw.mid(1);
    else if (raw == QLatin1String("~"))
        return { QDir::homePath() + QLatin1Char('/') };

    if (!raw.startsWith(QLatin1Char('/')))
        return {};

    const int slashIdx = raw.lastIndexOf(QLatin1Char('/'));
    const QString parentPath = slashIdx == 0 ? QStringLiteral("/") : raw.left(slashIdx);
    const QString prefix = raw.mid(slashIdx + 1);

    QDir dir(parentPath);
    if (!dir.exists())
        return {};

    QDir::Filters filters = QDir::Dirs | QDir::NoDotAndDotDot;
    if (prefix.startsWith(QLatin1Char('.')))
        filters |= QDir::Hidden;

    QStringList matches;
    const QFileInfoList subdirs = dir.entryInfoList(filters, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& fi : subdirs) {
        if (prefix.isEmpty() || fi.fileName().startsWith(prefix, Qt::CaseInsensitive)) {
            matches.append(fi.filePath() + QLatin1Char('/'));
            if (matches.size() >= 12)
                break;
        }
    }
    return matches;
}

} // namespace nest::core
