#pragma once

#include <qcache.h>
#include <qhash.h>
#include <qimage.h>
#include <qmutex.h>
#include <qquickimageprovider.h>
#include <qstringlist.h>
#include <qthreadpool.h>

#include <memory>

namespace nest::core {

class IconProvider : public QQuickImageProvider {
public:
    IconProvider();
    ~IconProvider() override;
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
    static QImage renderIconImage(const QString& iconName, int size);
    [[nodiscard]] static QString canonicalIconKey(const QString& iconName, int size);
    static void reloadAll();
    static void trimCaches();
    static void setForceNestTheme(bool force);
    [[nodiscard]] static bool forceNestTheme();
    static QString detectSystemIconTheme();
    static bool isNestIconThemeActive();

private:
    QImage loadIconUnencoded(const QString& iconName, int w, int h,
                             const QString& accentColor = QString(),
                             bool preferNest = false,
                             bool isLight = false);
    struct ThemeDir {
        QString relPath;
        int size = 48;
        bool scalable = false;
    };

    struct IconThemeData {
        QString baseDir;
        QStringList inherits;
        QList<ThemeDir> dirs;
    };

    void initThemes();
    void loadTheme(const QString& themeName, QStringList& orderedNames);
    [[nodiscard]] QString resolveIconPath(const QString& iconName, int targetSize, bool preferNest = false);
    [[nodiscard]] QString findInThemeChain(const QString& name, int targetSize, bool preferNest = false);
    static QImage renderFallbackGlyph(const QString& iconName, int w, int h);

    QMutex m_mutex;
    QStringList m_iconBaseDirs;
    QStringList m_themeChain;
    QHash<QString, IconThemeData> m_themes;
    QHash<QString, QString> m_pathCache;
    QCache<QString, QImage> m_imageCache;
    bool m_nestThemeActive = false;
    int m_generation = 0;
};

class ThumbnailProvider : public QQuickAsyncImageProvider {
public:
    struct CacheStore {
        QMutex mutex;
        QCache<QString, QImage> memCache;
        QCache<QString, bool> missCache;
    };

    ThumbnailProvider();
    ~ThumbnailProvider() override;

    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;
    static void trimCaches();
    static void setMaxCacheBytes(qsizetype bytes);

private:
    QThreadPool m_pool;
    QThreadPool m_diskPool;
    std::atomic_int m_lifoSeq{0};
    std::shared_ptr<CacheStore> m_store;
};

} // namespace nest::core
