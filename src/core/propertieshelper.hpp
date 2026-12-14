#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include <atomic>
#include <memory>

namespace nest::core {

class PropertiesHelper : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString iconName READ iconName NOTIFY changed)
    Q_PROPERTY(QString thumbnailPath READ thumbnailPath NOTIFY changed)
    Q_PROPERTY(QString typeLabel READ typeLabel NOTIFY changed)
    Q_PROPERTY(QString location READ location NOTIFY changed)
    Q_PROPERTY(QString sizeLabel READ sizeLabel NOTIFY sizeChanged)
    Q_PROPERTY(QString modifiedLabel READ modifiedLabel NOTIFY changed)
    Q_PROPERTY(QString permissionsLabel READ permissionsLabel NOTIFY changed)
    Q_PROPERTY(QString ownerName READ ownerName NOTIFY changed)
    Q_PROPERTY(QString groupName READ groupName NOTIFY changed)
    Q_PROPERTY(int unixMode READ unixMode NOTIFY changed)
    Q_PROPERTY(QString octalPermissions READ octalPermissions NOTIFY changed)
    Q_PROPERTY(bool canEditPermissions READ canEditPermissions NOTIFY changed)
    Q_PROPERTY(QVariantList metadataRows READ metadataRows NOTIFY metadataChanged)
    Q_PROPERTY(bool metadataLoading READ metadataLoading NOTIFY metadataChanged)
    Q_PROPERTY(bool singleFile READ singleFile NOTIFY changed)
    Q_PROPERTY(bool isDir READ isDir NOTIFY changed)
    Q_PROPERTY(bool isSymlink READ isSymlink NOTIFY changed)
    Q_PROPERTY(QString symlinkTarget READ symlinkTarget NOTIFY changed)
    Q_PROPERTY(bool executable READ executable NOTIFY changed)
    Q_PROPERTY(bool canToggleExecutable READ canToggleExecutable NOTIFY changed)
    Q_PROPERTY(bool calculating READ calculating NOTIFY sizeChanged)
    Q_PROPERTY(QString targetPath READ targetPath NOTIFY changed)
    Q_PROPERTY(QString sha256Hash READ sha256Hash NOTIFY hashesChanged)
    Q_PROPERTY(QString md5Hash READ md5Hash NOTIFY hashesChanged)
    Q_PROPERTY(bool hashesLoading READ hashesLoading NOTIFY hashesChanged)
    Q_PROPERTY(bool hashesCalculated READ hashesCalculated NOTIFY hashesChanged)

public:
    explicit PropertiesHelper(QObject* parent = nullptr);
    ~PropertiesHelper() override;

    [[nodiscard]] QString title() const { return m_title; }
    [[nodiscard]] QString iconName() const { return m_iconName; }
    [[nodiscard]] QString thumbnailPath() const { return m_thumbnailPath; }
    [[nodiscard]] QString typeLabel() const { return m_typeLabel; }
    [[nodiscard]] QString location() const { return m_location; }
    [[nodiscard]] QString sizeLabel() const { return m_sizeLabel; }
    [[nodiscard]] QString modifiedLabel() const { return m_modifiedLabel; }
    [[nodiscard]] QString permissionsLabel() const { return m_permissionsLabel; }
    [[nodiscard]] QString ownerName() const { return m_ownerName; }
    [[nodiscard]] QString groupName() const { return m_groupName; }
    [[nodiscard]] int unixMode() const { return m_unixMode; }
    [[nodiscard]] QString octalPermissions() const { return m_octalPermissions; }
    [[nodiscard]] bool canEditPermissions() const { return m_canEditPermissions; }
    [[nodiscard]] QVariantList metadataRows() const { return m_metadataRows; }
    [[nodiscard]] bool metadataLoading() const { return m_metadataLoading; }
    [[nodiscard]] bool singleFile() const { return m_singleFile; }
    [[nodiscard]] bool isDir() const { return m_isDir; }
    [[nodiscard]] bool isSymlink() const { return m_isSymlink; }
    [[nodiscard]] QString symlinkTarget() const { return m_symlinkTarget; }
    [[nodiscard]] bool executable() const { return m_executable; }
    [[nodiscard]] bool canToggleExecutable() const { return m_canToggleExecutable; }
    [[nodiscard]] bool calculating() const { return m_calculating; }
    [[nodiscard]] QString targetPath() const { return m_targetPath; }
    [[nodiscard]] QString sha256Hash() const { return m_sha256Hash; }
    [[nodiscard]] QString md5Hash() const { return m_md5Hash; }
    [[nodiscard]] bool hashesLoading() const { return m_hashesLoading; }
    [[nodiscard]] bool hashesCalculated() const { return m_hashesCalculated; }

    static QVariantList extractMetadataSync(const QString& path, const QString& mimeType);

    Q_INVOKABLE void inspect(const QStringList& paths);
    Q_INVOKABLE void calculateHashes();
    Q_INVOKABLE bool setExecutable(bool exec);
    Q_INVOKABLE bool setPermissionBit(int bit, bool enabled);
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void sizeChanged();
    void metadataChanged();
    void hashesChanged();

private:
    void startSizeCalculation(const QStringList& paths);
    void startMetadataExtraction(const QString& path, const QString& mimeType);
    void refreshPermissionsFromStat();

    QString m_targetPath;
    QString m_title;
    QString m_iconName;
    QString m_thumbnailPath;
    QString m_typeLabel;
    QString m_location;
    QString m_sizeLabel;
    QString m_modifiedLabel;
    QString m_permissionsLabel;
    QString m_ownerName;
    QString m_groupName;
    int m_unixMode = 0;
    QString m_octalPermissions;
    bool m_canEditPermissions = false;
    QVariantList m_metadataRows;
    bool m_metadataLoading = false;
    bool m_singleFile = false;
    bool m_isDir = false;
    bool m_isSymlink = false;
    QString m_symlinkTarget;
    bool m_executable = false;
    bool m_canToggleExecutable = false;
    bool m_calculating = false;

    quint64 m_generation = 0;
    quint64 m_metaGen = 0;
    quint64 m_hashGen = 0;
    QString m_sha256Hash;
    QString m_md5Hash;
    bool m_hashesLoading = false;
    bool m_hashesCalculated = false;
    std::shared_ptr<std::atomic_bool> m_cancelFlag;
};

} // namespace nest::core
