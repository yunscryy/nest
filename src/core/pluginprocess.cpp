#include "pluginprocess.hpp"

#include <qdir.h>
#include <qfileinfo.h>

namespace nest::core {

PluginProcessManager::PluginProcessManager(QObject* parent)
    : QObject(parent) {}

PluginProcessManager::~PluginProcessManager() {
    const auto ids = m_running.keys();
    for (int id : ids)
        cancel(id);
}

int PluginProcessManager::run(const QString& pluginId, const QString& program, const QStringList& args,
    const QString& workingDir, const QVariantMap& env) {
    if (pluginId.isEmpty() || program.trimmed().isEmpty())
        return -1;

    const int reqId = m_nextId++;
    auto* proc = new QProcess(this);

    if (!workingDir.isEmpty() && QFileInfo::exists(workingDir))
        proc->setWorkingDirectory(workingDir);

    if (!env.isEmpty()) {
        QProcessEnvironment penv = QProcessEnvironment::systemEnvironment();
        for (auto it = env.constBegin(); it != env.constEnd(); ++it)
            penv.insert(it.key(), it.value().toString());
        proc->setProcessEnvironment(penv);
    }

    ProcessEntry entry;
    entry.id = reqId;
    entry.pluginId = pluginId;
    entry.process = proc;
    m_running.insert(reqId, entry);

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, reqId]() {
        auto it = m_running.find(reqId);
        if (it == m_running.end() || !it->process)
            return;
        const QByteArray chunk = it->process->readAllStandardOutput();
        if (!chunk.isEmpty()) {
            it->stdOutBuf.append(chunk);
            emit output(reqId, it->pluginId, QString::fromUtf8(chunk), QString());
        }
    });

    connect(proc, &QProcess::readyReadStandardError, this, [this, reqId]() {
        auto it = m_running.find(reqId);
        if (it == m_running.end() || !it->process)
            return;
        const QByteArray chunk = it->process->readAllStandardError();
        if (!chunk.isEmpty()) {
            it->stdErrBuf.append(chunk);
            emit output(reqId, it->pluginId, QString(), QString::fromUtf8(chunk));
        }
    });

    connect(proc, &QProcess::finished, this, [this, reqId](int exitCode, QProcess::ExitStatus status) {
        auto it = m_running.find(reqId);
        if (it == m_running.end())
            return;
        ProcessEntry done = it.value();
        m_running.erase(it);
        if (done.process) {
            done.stdOutBuf.append(done.process->readAllStandardOutput());
            done.stdErrBuf.append(done.process->readAllStandardError());
            done.process->deleteLater();
        }
        const QString errStr = (status == QProcess::CrashExit) ? QStringLiteral("Process crashed") : QString();
        emit finished(reqId, done.pluginId, exitCode, QString::fromUtf8(done.stdOutBuf),
            QString::fromUtf8(done.stdErrBuf), errStr);
    });

    connect(proc, &QProcess::errorOccurred, this, [this, reqId](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart)
            return;
        auto it = m_running.find(reqId);
        if (it == m_running.end())
            return;
        ProcessEntry done = it.value();
        m_running.erase(it);
        const QString errMsg = done.process ? done.process->errorString() : QStringLiteral("Failed to start process");
        if (done.process)
            done.process->deleteLater();
        emit finished(reqId, done.pluginId, -1, QString(), QString(), errMsg);
    });

    proc->start(program, args);
    return reqId;
}

bool PluginProcessManager::cancel(int requestId) {
    auto it = m_running.find(requestId);
    if (it == m_running.end())
        return false;
    ProcessEntry entry = it.value();
    m_running.erase(it);
    if (entry.process) {
        entry.process->disconnect(this);
        if (entry.process->state() != QProcess::NotRunning) {
            entry.process->terminate();
            if (!entry.process->waitForFinished(300))
                entry.process->kill();
        }
        entry.process->deleteLater();
    }
    return true;
}

void PluginProcessManager::cancelAllForPlugin(const QString& pluginId) {
    QList<int> toCancel;
    for (auto it = m_running.constBegin(); it != m_running.constEnd(); ++it) {
        if (it->pluginId == pluginId)
            toCancel.append(it.key());
    }
    for (int id : toCancel)
        cancel(id);
}

bool PluginProcessManager::isRunning(int requestId) const {
    return m_running.contains(requestId);
}

} // namespace nest::core
