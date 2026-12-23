#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>

namespace nest::core {

class MimeApps : public QObject {
    Q_OBJECT
    QML_ELEMENT

public:
    explicit MimeApps(QObject* parent = nullptr);

    Q_INVOKABLE QString mimeTypeForPath(const QString& path) const;
    Q_INVOKABLE QString defaultAppForPath(const QString& path) const;
    Q_INVOKABLE bool hasExternalDefaultAppForPath(const QString& path) const;
    Q_INVOKABLE bool setDefaultApp(const QString& path, const QString& desktopId);
    Q_INVOKABLE bool openFile(const QString& path);
    Q_INVOKABLE bool launchExecutable(const QString& path, bool makeExecutableFirst = false);
    Q_INVOKABLE QVariantList appsForPath(const QString& path) const;
    Q_INVOKABLE bool openWith(const QString& desktopId, const QStringList& paths);
    Q_INVOKABLE bool openTerminal(const QString& dirPath);

    static QVariantList detectInstalledTerminals();
    static QString detectAutoTerminalName();

signals:
    void errorMessage(const QString& message);
    void noDefaultAppForFile(const QString& path);
    void executablePermissionRequired(const QString& path);
};

} // namespace nest::core
