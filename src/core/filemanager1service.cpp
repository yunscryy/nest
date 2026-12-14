#include "filemanager1service.hpp"

#include <qcoreapplication.h>
#include <qdbusconnection.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qprocess.h>
#include <qurl.h>

#include "appcontroller.hpp"

namespace nest::core {

namespace {

constexpr QLatin1StringView kFileManager1Service("org.freedesktop.FileManager1");
constexpr QLatin1StringView kFileManager1ObjectPath("/org/freedesktop/FileManager1");

} // namespace

FileManager1Adaptor::FileManager1Adaptor(FileManager1Service* service)
    : QDBusAbstractAdaptor(service), m_service(service) {}

void FileManager1Adaptor::ShowFolders(const QStringList& uriList, const QString& startUpId) {
    if (m_service)
        m_service->showFolders(uriList, startUpId);
}

void FileManager1Adaptor::ShowItems(const QStringList& uriList, const QString& startUpId) {
    if (m_service)
        m_service->showItems(uriList, startUpId);
}

void FileManager1Adaptor::ShowItemProperties(const QStringList& uriList, const QString& startUpId) {
    if (m_service)
        m_service->showItemProperties(uriList, startUpId);
}

QString FileManager1Adaptor::SortOrderForUrl(const QString& url, QString& order) {
    Q_UNUSED(url);
    order = QStringLiteral("ascending");
    return QStringLiteral("name");
}

FileManager1Service::FileManager1Service(bool quitOnIdle, QObject* parent)
    : QObject(parent), m_quitOnIdle(quitOnIdle) {
    new FileManager1Adaptor(this);
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(15000);
    connect(&m_idleTimer, &QTimer::timeout, this, []() {
        QCoreApplication::quit();
    });
}

FileManager1Service::~FileManager1Service() {
    if (m_registered) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterObject(kFileManager1ObjectPath);
        bus.unregisterService(kFileManager1Service);
    }
}

bool FileManager1Service::start() {
    if (m_registered)
        return true;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    if (!bus.registerObject(kFileManager1ObjectPath, this))
        return false;
    if (!bus.registerService(kFileManager1Service)) {
        bus.unregisterObject(kFileManager1ObjectPath);
        return false;
    }
    m_registered = true;
    bumpIdleTimer();
    return true;
}

void FileManager1Service::bumpIdleTimer() {
    if (m_quitOnIdle)
        m_idleTimer.start();
}

QStringList FileManager1Service::normalizeLocalPaths(const QStringList& uriList) {
    QStringList out;
    out.reserve(uriList.size());
    for (const QString& raw : uriList) {
        QString p = raw.trimmed();
        if (p.isEmpty())
            continue;
        if (p.startsWith(QLatin1String("file://")))
            p = QUrl(p).toLocalFile();
        p = QDir::cleanPath(p);
        if (!p.isEmpty() && QFileInfo::exists(p))
            out.append(p);
    }
    return out;
}

void FileManager1Service::showFolders(const QStringList& uriList, const QString& startUpId) {
    Q_UNUSED(startUpId);
    bumpIdleTimer();
    const QStringList rawPaths = normalizeLocalPaths(uriList);
    QStringList dirs;
    QStringList revealFiles;
    for (const QString& p : rawPaths) {
        const QFileInfo fi(p);
        if (fi.isDir())
            dirs.append(fi.absoluteFilePath());
        else
            revealFiles.append(fi.absoluteFilePath());
    }
    if (!revealFiles.isEmpty()) {
        QStringList ipcPayload;
        ipcPayload.reserve(revealFiles.size() + dirs.size());
        for (const QString& f : std::as_const(revealFiles))
            ipcPayload.append(QStringLiteral("__REVEAL__:") + f);
        for (const QString& d : std::as_const(dirs))
            ipcPayload.append(d);

        if (AppController::readSavedWindowMode() == QLatin1String("single") &&
            AppController::trySendToExistingInstance(ipcPayload)) {
            return;
        }

        QStringList args;
        for (const QString& f : std::as_const(revealFiles)) {
            args.append(QStringLiteral("--reveal"));
            args.append(f);
        }
        args.append(dirs);
        QProcess::startDetached(QCoreApplication::applicationFilePath(), args);
        return;
    }

    if (dirs.isEmpty())
        dirs.append(QDir::homePath());

    if (AppController::readSavedWindowMode() == QLatin1String("single") &&
        AppController::trySendToExistingInstance(dirs)) {
        return;
    }

    QProcess::startDetached(QCoreApplication::applicationFilePath(), dirs);
}

void FileManager1Service::showItems(const QStringList& uriList, const QString& startUpId) {
    Q_UNUSED(startUpId);
    bumpIdleTimer();
    const QStringList paths = normalizeLocalPaths(uriList);
    if (paths.isEmpty()) {
        showFolders({}, startUpId);
        return;
    }

    QStringList ipcPayload;
    ipcPayload.reserve(paths.size());
    for (const QString& p : paths)
        ipcPayload.append(QStringLiteral("__REVEAL__:") + p);

    if (AppController::trySendToExistingInstance(ipcPayload))
        return;

    QStringList args;
    for (const QString& p : paths) {
        args.append(QStringLiteral("--reveal"));
        args.append(p);
    }
    QProcess::startDetached(QCoreApplication::applicationFilePath(), args);
}

void FileManager1Service::showItemProperties(const QStringList& uriList, const QString& startUpId) {
    Q_UNUSED(startUpId);
    bumpIdleTimer();
    const QStringList paths = normalizeLocalPaths(uriList);
    if (paths.isEmpty())
        return;

    QStringList ipcPayload;
    ipcPayload.reserve(paths.size());
    for (const QString& p : paths)
        ipcPayload.append(QStringLiteral("__PROPS__:") + p);

    if (AppController::trySendToExistingInstance(ipcPayload))
        return;

    QStringList args;
    for (const QString& p : paths) {
        args.append(QStringLiteral("--properties"));
        args.append(p);
    }
    QProcess::startDetached(QCoreApplication::applicationFilePath(), args);
}

} // namespace nest::core
