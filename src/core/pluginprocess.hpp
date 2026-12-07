#pragma once

#include <qhash.h>
#include <qobject.h>
#include <qprocess.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qvariant.h>

namespace nest::core {

class PluginProcessManager : public QObject {
    Q_OBJECT

public:
    explicit PluginProcessManager(QObject* parent = nullptr);
    ~PluginProcessManager() override;

    Q_INVOKABLE int run(const QString& pluginId, const QString& program, const QStringList& args = {},
        const QString& workingDir = QString(), const QVariantMap& env = {});
    Q_INVOKABLE bool cancel(int requestId);
    Q_INVOKABLE void cancelAllForPlugin(const QString& pluginId);
    Q_INVOKABLE bool isRunning(int requestId) const;

signals:
    void output(int requestId, const QString& pluginId, const QString& stdOut, const QString& stdErr);
    void finished(int requestId, const QString& pluginId, int exitCode, const QString& stdOut,
        const QString& stdErr, const QString& errorString);

private:
    struct ProcessEntry {
        int id = 0;
        QString pluginId;
        QProcess* process = nullptr;
        QByteArray stdOutBuf;
        QByteArray stdErrBuf;
    };

    int m_nextId = 1;
    QHash<int, ProcessEntry> m_running;
};

} // namespace nest::core
