#include "fileopsmanager.hpp"

#include <qdir.h>
#include <qdiriterator.h>
#include <qelapsedtimer.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qset.h>
#include <qstandardpaths.h>
#include <qtimer.h>
#include <quuid.h>

#include <unistd.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>

#include "archivehelper.hpp"
#include "formatutils.hpp"
#include "i18n.hpp"
#include "trashhelper.hpp"

namespace nest::core {

namespace {

void splitNameAndExt(const QString& rawName, bool isDir, QString& outStem, QString& outExt) {
    if (isDir || (rawName.startsWith(QLatin1Char('.')) && rawName.indexOf(QLatin1Char('.'), 1) < 0)) {
        outStem = rawName;
        outExt.clear();
        return;
    }
    static const QStringList kCompoundExts = {
        QStringLiteral("tar.gz"), QStringLiteral("tar.zst"), QStringLiteral("tar.xz"),
        QStringLiteral("tar.bz2"), QStringLiteral("tar.lz"), QStringLiteral("tar.lzma"),
    };
    for (const QString& ce : kCompoundExts) {
        const QString dotCe = QLatin1Char('.') + ce;
        if (rawName.endsWith(dotCe, Qt::CaseInsensitive) && rawName.size() > dotCe.size()) {
            outStem = rawName.left(rawName.size() - dotCe.size());
            outExt = ce;
            return;
        }
    }
    const qsizetype dot = rawName.lastIndexOf(QLatin1Char('.'));
    if (dot > 0 && dot + 1 < rawName.size()) {
        outStem = rawName.left(dot);
        outExt = rawName.mid(dot + 1);
    } else {
        outStem = rawName;
        outExt.clear();
    }
}

QString uniqueKeepBothPath(const QString& targetPath) {
    const QFileInfo fi(targetPath);
    const QString dir = fi.absolutePath();
    const bool isDir = fi.isDir();
    const QString rawName = fi.fileName();

    QString stem;
    QString ext;
    splitNameAndExt(rawName, isDir, stem, ext);

    int startIdx = 1;
    static const QRegularExpression re(QStringLiteral(R"( \((\d+)\)$)"));
    const QRegularExpressionMatch m = re.match(stem);
    if (m.hasMatch()) {
        startIdx = std::max(1, m.captured(1).toInt() + 1);
        stem.chop(m.capturedLength());
    }

    for (int i = startIdx; i < startIdx + 10000; ++i) {
        const QString copyTag = QStringLiteral(" (%1)").arg(i);
        const QString name = ext.isEmpty() ? (stem + copyTag) : (stem + copyTag + QLatin1Char('.') + ext);
        const QString candidate = dir + QLatin1Char('/') + name;
        if (!QFileInfo::exists(candidate) && !QFileInfo(candidate).isSymLink())
            return candidate;
    }
    return targetPath + QStringLiteral(" (1)");
}

QString formatEntryMeta(const QFileInfo& fi) {
    if (!fi.exists() && !fi.isSymLink())
        return {};
    const QString sizeStr = (!fi.isSymLink() && fi.isDir())
                                ? I18n::instance()->tr(QStringLiteral("folder"))
                                : formatBytes(fi.size());
    return QStringLiteral("%1 · %2").arg(sizeStr, formatDateTime(fi.lastModified()));
}

void collectWorkTree(const QString& src, const QString& dst, QList<QPair<QString, QString>>& dirs,
    QList<QPair<QString, QString>>& files, qint64& totalBytes, const std::atomic_bool& cancelled) {
    if (cancelled.load())
        return;

    const QFileInfo fi(src);
    if (fi.isSymLink()) {
        files.append({ src, dst });
        return;
    }
    if (fi.isDir()) {
        dirs.append({ src, dst });
        QDir dir(src);
        const QFileInfoList children =
            dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo& child : children) {
            if (cancelled.load())
                return;
            collectWorkTree(child.filePath(), dst + QLatin1Char('/') + child.fileName(), dirs, files, totalBytes,
                cancelled);
        }
        return;
    }
    files.append({ src, dst });
    totalBytes += std::max<qint64>(0, fi.size());
}

bool isUserCancelledPkexec(int exitCode, const QString& stderrText) {
    if (exitCode == 126 || exitCode == 127)
        return true;
    const QString low = stderrText.toLower();
    return low.contains(QLatin1String("notauthorizeddismissed")) ||
           low.contains(QLatin1String("dismissed")) ||
           low.contains(QLatin1String("cancelled")) ||
           low.contains(QLatin1String("canceled"));
}

bool runPkexecCommand(const QStringList& cmdAndArgs, bool* outCancelled = nullptr, QString* outError = nullptr) {
    if (outCancelled)
        *outCancelled = false;
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        if (outError)
            *outError = QStringLiteral("pkexec is not available");
        return false;
    }
    QProcess proc;
    proc.start(pkexec, cmdAndArgs);
    if (!proc.waitForStarted(5000)) {
        if (outError)
            *outError = proc.errorString();
        return false;
    }
    if (!proc.waitForFinished(180000)) {
        proc.kill();
        if (outError)
            *outError = QStringLiteral("pkexec timed out");
        return false;
    }
    if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0)
        return true;

    const QString errText = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    const bool cancelled = isUserCancelledPkexec(proc.exitCode(), errText);
    if (outCancelled)
        *outCancelled = cancelled;
    if (outError && !cancelled && !errText.isEmpty())
        *outError = errText;
    return false;
}

QString uniqueSymlinkPath(const QString& destDir, const QString& targetBaseName, bool isDir, bool sameDir) {
    const QString cleanDir = QDir::cleanPath(destDir);
    if (!sameDir) {
        const QString direct = cleanDir + QLatin1Char('/') + targetBaseName;
        if (!QFileInfo::exists(direct) && !QFileInfo(direct).isSymLink())
            return direct;
    }
    QString stem;
    QString ext;
    splitNameAndExt(targetBaseName, isDir, stem, ext);

    // Strip trailing " (link)" or " (link N)" if chaining
    static const QRegularExpression linkRe(QStringLiteral(R"( \(link(?: (\d+))?\)$)"));
    const QRegularExpressionMatch lm = linkRe.match(stem);
    if (lm.hasMatch())
        stem.chop(lm.capturedLength());

    auto buildCand = [&](const QString& tag) {
        const QString name = ext.isEmpty() ? (stem + tag) : (stem + tag + QLatin1Char('.') + ext);
        return cleanDir + QLatin1Char('/') + name;
    };

    const QString firstLink = buildCand(QStringLiteral(" (link)"));
    if (!QFileInfo::exists(firstLink) && !QFileInfo(firstLink).isSymLink())
        return firstLink;
    for (int i = 2; i < 10000; ++i) {
        const QString cand = buildCand(QStringLiteral(" (link %1)").arg(i));
        if (!QFileInfo::exists(cand) && !QFileInfo(cand).isSymLink())
            return cand;
    }
    return firstLink;
}

bool executeTwoPhaseRenames(const QList<QPair<QString, QString>>& rawPairs, QString* outError = nullptr,
    bool* outCancelled = nullptr) {
    if (outCancelled)
        *outCancelled = false;
    const auto* tr = I18n::instance();
    if (rawPairs.isEmpty())
        return true;

    struct PlannedRename {
        QString src;
        QString dst;
        QString tmp;
        QString dir;
    };
    QList<PlannedRename> plan;
    QSet<QString> srcSet;
    QSet<QString> dstSet;

    for (const auto& pair : rawPairs) {
        const QString src = QDir::cleanPath(pair.first);
        const QString dst = QDir::cleanPath(pair.second);
        const QFileInfo fi(src);
        if (!fi.exists() && !fi.isSymLink()) {
            if (outError)
                *outError = fi.fileName();
            return false;
        }
        if (src == dst)
            continue;
        if (dstSet.contains(dst)) {
            if (outError)
                *outError = tr->arg1(QStringLiteral("err_exists_body"), QFileInfo(dst).fileName());
            return false;
        }
        dstSet.insert(dst);
        srcSet.insert(src);
        plan.append({ src, dst, QString(), QDir::cleanPath(fi.absolutePath()) });
    }
    if (plan.isEmpty())
        return true;

    for (const PlannedRename& p : std::as_const(plan)) {
        const QFileInfo dstFi(p.dst);
        if ((dstFi.exists() || dstFi.isSymLink()) && !srcSet.contains(p.dst)) {
            if (outError)
                *outError = tr->arg1(QStringLiteral("err_exists_body"), dstFi.fileName());
            return false;
        }
    }

    const QString token = QUuid::createUuid().toString(QUuid::Id128).left(12);
    bool needsPkexec = false;
    for (int i = 0; i < plan.size(); ++i) {
        plan[i].tmp = QDir::cleanPath(plan[i].dir + QStringLiteral("/.__nest_batch_%1_%2").arg(token).arg(i));
        if (!QFileInfo(plan[i].dir).isWritable())
            needsPkexec = true;
    }

    auto doNormalRename = [](const QString& from, const QString& to) {
        const QByteArray a = QFile::encodeName(from);
        const QByteArray b = QFile::encodeName(to);
        return std::rename(a.constData(), b.constData()) == 0;
    };

    if (!needsPkexec) {
        int phased = 0;
        bool permError = false;
        for (int i = 0; i < plan.size(); ++i) {
            if (doNormalRename(plan[i].src, plan[i].tmp)) {
                ++phased;
            } else {
                if (errno == EACCES || errno == EPERM)
                    permError = true;
                break;
            }
        }
        if (phased == plan.size()) {
            int finalized = 0;
            for (int i = 0; i < plan.size(); ++i) {
                if (doNormalRename(plan[i].tmp, plan[i].dst)) {
                    ++finalized;
                } else {
                    if (errno == EACCES || errno == EPERM)
                        permError = true;
                    break;
                }
            }
            if (finalized == plan.size())
                return true;
            for (int i = finalized - 1; i >= 0; --i)
                doNormalRename(plan[i].dst, plan[i].tmp);
        }
        for (int i = phased - 1; i >= 0; --i)
            doNormalRename(plan[i].tmp, plan[i].src);

        if (!permError) {
            if (outError)
                *outError = QString::fromLocal8Bit(strerror(errno));
            return false;
        }
        needsPkexec = true;
    }

    if (needsPkexec) {
        QStringList mvArgs;
        for (const PlannedRename& p : std::as_const(plan))
            mvArgs << p.src << p.tmp;
        for (const PlannedRename& p : std::as_const(plan))
            mvArgs << p.tmp << p.dst;
        QStringList cmd = {
            QStringLiteral("sh"),
            QStringLiteral("-c"),
            QStringLiteral("set -e; while [ \"$#\" -ge 2 ]; do mv -n -- \"$1\" \"$2\"; shift 2; done"),
            QStringLiteral("nest-batch-rename"),
        };
        cmd.append(mvArgs);
        return runPkexecCommand(cmd, outCancelled, outError);
    }
    return false;
}

} // namespace

FileOpsManager::FileOpsManager(QObject* parent)
    : QAbstractListModel(parent) {
    m_pool.setMaxThreadCount(3);
}

FileOpsManager::~FileOpsManager() {
    for (const auto& job : std::as_const(m_allJobs)) {
        job->cancelRequested.store(true);
        QMutexLocker locker(&job->conflictMutex);
        job->conflictDecision = QStringLiteral("cancel");
        job->conflictWait.wakeAll();
    }
    m_pool.waitForDone(2000);
}

int FileOpsManager::rowCount(const QModelIndex& parent) const {
    if (parent.isValid())
        return 0;
    return static_cast<int>(m_jobs.size());
}

QVariant FileOpsManager::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_jobs.size())
        return {};
    const auto& j = m_jobs.at(index.row());
    switch (role) {
    case JobIdRole:
        return j->id;
    case TitleRole:
        return j->title;
    case DetailRole:
        return j->detail;
    case ProgressRole:
        return j->progress;
    case SpeedTextRole:
        return j->speedText;
    case IndeterminateRole:
        return j->indeterminate;
    case DoneRole:
        return j->done;
    case CancelledRole:
        return j->cancelled;
    default:
        return {};
    }
}

QHash<int, QByteArray> FileOpsManager::roleNames() const {
    return {
        { JobIdRole, "jobId" },
        { TitleRole, "title" },
        { DetailRole, "detail" },
        { ProgressRole, "progress" },
        { SpeedTextRole, "speedText" },
        { IndeterminateRole, "indeterminate" },
        { DoneRole, "done" },
        { CancelledRole, "cancelled" },
    };
}

int FileOpsManager::activeCount() const {
    int n = 0;
    for (const auto& j : m_jobs) {
        if (!j->done)
            ++n;
    }
    return n;
}

qreal FileOpsManager::overallProgress() const {
    int active = 0;
    qreal sum = 0.0;
    for (const auto& j : m_jobs) {
        if (!j->done) {
            ++active;
            sum += j->indeterminate ? 0.25 : j->progress;
        }
    }
    return active > 0 ? std::clamp(sum / static_cast<qreal>(active), 0.0, 1.0) : 0.0;
}

int FileOpsManager::findJobIndex(int jobId) const {
    for (int i = 0; i < m_jobs.size(); ++i) {
        if (m_jobs.at(i)->id == jobId)
            return i;
    }
    return -1;
}

std::shared_ptr<FileOpsManager::JobState> FileOpsManager::findAnyJob(int jobId) const {
    for (const auto& j : m_allJobs) {
        if (j->id == jobId)
            return j;
    }
    for (const auto& j : m_jobs) {
        if (j->id == jobId)
            return j;
    }
    return {};
}

std::shared_ptr<FileOpsManager::JobState> FileOpsManager::createJob(const QString& title, bool indeterminate, bool showInDock) {
    auto job = std::make_shared<JobState>();
    job->id = m_nextJobId++;
    job->title = title;
    job->indeterminate = indeterminate;
    job->shownInDock = showInDock;
    job->wallTimer.start();
    m_allJobs.append(job);

    if (showInDock) {
        const int row = static_cast<int>(m_jobs.size());
        beginInsertRows(QModelIndex(), row, row);
        m_jobs.append(job);
        endInsertRows();

        emit countChanged();
        emit activeCountChanged();
        emit overallProgressChanged();
    }
    return job;
}

void FileOpsManager::promoteJobToDock(const std::shared_ptr<JobState>& job) {
    if (!job || job->shownInDock.load() || job->done)
        return;
    QMetaObject::invokeMethod(
        this,
        [this, job]() {
            if (!m_allJobs.contains(job) || job->done || job->shownInDock.load())
                return;
            job->shownInDock.store(true);
            const int row = static_cast<int>(m_jobs.size());
            beginInsertRows(QModelIndex(), row, row);
            m_jobs.append(job);
            endInsertRows();

            emit countChanged();
            emit activeCountChanged();
            emit overallProgressChanged();
        },
        Qt::QueuedConnection);
}

void FileOpsManager::updateJob(int jobId, const QString& detail, qreal progress, const QString& speedText) {
    QMetaObject::invokeMethod(
        this,
        [this, jobId, detail, progress, speedText]() {
            const auto job = findAnyJob(jobId);
            if (!job)
                return;
            job->detail = detail;
            job->progress = std::clamp(progress, 0.0, 1.0);
            job->speedText = speedText;
            const int idx = findJobIndex(jobId);
            if (idx >= 0) {
                const QModelIndex mi = index(idx, 0);
                emit dataChanged(mi, mi, { DetailRole, ProgressRole, SpeedTextRole });
                emit overallProgressChanged();
            }
        },
        Qt::QueuedConnection);
}

void FileOpsManager::finishJob(int jobId, bool cancelled) {
    QMetaObject::invokeMethod(
        this,
        [this, jobId, cancelled]() {
            const auto job = findAnyJob(jobId);
            if (!job)
                return;
            job->done = true;
            job->cancelled = cancelled;
            if (!cancelled)
                job->progress = 1.0;
            m_allJobs.removeOne(job);
            const int idx = findJobIndex(jobId);
            if (idx >= 0) {
                const QModelIndex mi = index(idx, 0);
                emit dataChanged(mi, mi);
                emit activeCountChanged();
                emit overallProgressChanged();
                removeJobLater(jobId);
            }
        },
        Qt::QueuedConnection);
}

void FileOpsManager::removeJobLater(int jobId) {
    QTimer::singleShot(2800, this, [this, jobId]() {
        const int idx = findJobIndex(jobId);
        if (idx < 0)
            return;
        beginRemoveRows(QModelIndex(), idx, idx);
        m_jobs.removeAt(idx);
        endRemoveRows();
        emit countChanged();
        emit activeCountChanged();
        emit overallProgressChanged();
    });
}

void FileOpsManager::clearCompletedJobs() {
    bool removed = false;
    for (int i = static_cast<int>(m_jobs.size()) - 1; i >= 0; --i) {
        if (m_jobs.at(i)->done) {
            beginRemoveRows(QModelIndex(), i, i);
            m_jobs.removeAt(i);
            endRemoveRows();
            removed = true;
        }
    }
    if (removed) {
        emit countChanged();
        emit activeCountChanged();
        emit overallProgressChanged();
    }
}

void FileOpsManager::cancelJob(int jobId) {
    const auto job = findAnyJob(jobId);
    if (!job)
        return;
    job->cancelRequested.store(true);
    if (job->onCancel)
        job->onCancel();
    {
        QMutexLocker locker(&job->conflictMutex);
        if (job->waitingConflict) {
            job->conflictDecision = QStringLiteral("cancel");
            job->conflictWait.wakeAll();
        }
    }
}

int FileOpsManager::beginExternalJob(const QString& title, const QString& detail, bool indeterminate,
    std::function<void()> onCancel) {
    const auto job = createJob(title, indeterminate, true);
    job->detail = detail;
    job->onCancel = std::move(onCancel);
    const int idx = findJobIndex(job->id);
    if (idx >= 0) {
        const QModelIndex mi = index(idx, 0);
        emit dataChanged(mi, mi, { DetailRole });
    }
    return job->id;
}

void FileOpsManager::updateExternalJob(int jobId, const QString& detail, qreal progress,
    const QString& speedText, bool indeterminate) {
    QMetaObject::invokeMethod(
        this,
        [this, jobId, detail, progress, speedText, indeterminate]() {
            const auto job = findAnyJob(jobId);
            if (!job || job->done)
                return;
            job->detail = detail;
            job->indeterminate = indeterminate;
            if (!indeterminate)
                job->progress = std::clamp(progress, 0.0, 1.0);
            job->speedText = speedText;
            const int idx = findJobIndex(jobId);
            if (idx >= 0) {
                const QModelIndex mi = index(idx, 0);
                emit dataChanged(mi, mi, { DetailRole, ProgressRole, SpeedTextRole, IndeterminateRole });
                emit overallProgressChanged();
            }
        },
        Qt::QueuedConnection);
}

void FileOpsManager::finishExternalJob(int jobId, bool cancelled) {
    finishJob(jobId, cancelled);
}

void FileOpsManager::resolveConflict(int jobId, const QString& action, bool applyToAll) {
    const auto job = findAnyJob(jobId);
    if (!job)
        return;
    QMutexLocker locker(&job->conflictMutex);
    if (applyToAll && action != QLatin1String("cancel"))
        job->applyAllAction = action;
    job->conflictDecision = action;
    if (action == QLatin1String("cancel"))
        job->cancelRequested.store(true);
    job->conflictWait.wakeAll();
}

QString FileOpsManager::askConflictAction(const std::shared_ptr<JobState>& job, const QString& src,
    const QString& dst, bool isDir, const QString& srcMetaOverride) {
    QMutexLocker locker(&job->conflictMutex);
    if (job->cancelRequested.load())
        return QStringLiteral("cancel");
    if (!job->applyAllAction.isEmpty())
        return job->applyAllAction;

    job->waitingConflict = true;
    job->conflictDecision.clear();

    QString srcMeta = formatEntryMeta(QFileInfo(src));
    if (srcMeta.isEmpty())
        srcMeta = srcMetaOverride.isEmpty() ? I18n::instance()->tr(QStringLiteral("archive_banner_title")) : srcMetaOverride;
    const QString dstMeta = formatEntryMeta(QFileInfo(dst));
    const int id = job->id;

    QMetaObject::invokeMethod(
        this,
        [this, id, src, dst, srcMeta, dstMeta, isDir]() {
            emit conflictDetected(id, src, dst, srcMeta, dstMeta, isDir);
        },
        Qt::QueuedConnection);

    while (job->conflictDecision.isEmpty() && !job->cancelRequested.load())
        job->conflictWait.wait(&job->conflictMutex, 250);

    job->waitingConflict = false;
    return job->conflictDecision.isEmpty() ? QStringLiteral("cancel") : job->conflictDecision;
}

bool FileOpsManager::copyFileStreamed(const std::shared_ptr<JobState>& job, const QString& src, const QString& dst,
    qint64& bytesDone, qint64 totalBytes, qint64 startMs, QString* errorOut, int* outErrno) {
    if (outErrno)
        *outErrno = 0;
    const QFileInfo srcInfo(src);
    if (srcInfo.isSymLink()) {
        if (QFileInfo::exists(dst) || QFileInfo(dst).isSymLink())
            QFile::remove(dst);
        if (!QFile::link(srcInfo.symLinkTarget(), dst)) {
            if (outErrno)
                *outErrno = errno;
            if (errorOut)
                *errorOut = QStringLiteral("Failed to copy symlink %1").arg(srcInfo.fileName());
            return false;
        }
        return true;
    }

    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) {
        if (outErrno)
            *outErrno = (in.error() == QFileDevice::PermissionsError) ? EACCES : errno;
        if (errorOut)
            *errorOut = QStringLiteral("Cannot open %1: %2").arg(srcInfo.fileName(), in.errorString());
        return false;
    }

    if (QFileInfo::exists(dst) || QFileInfo(dst).isSymLink())
        QFile::remove(dst);

    QFile out(dst);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outErrno)
            *outErrno = (out.error() == QFileDevice::PermissionsError) ? EACCES : errno;
        if (errorOut)
            *errorOut = QStringLiteral("Cannot write %1: %2").arg(QFileInfo(dst).fileName(), out.errorString());
        return false;
    }

    static constexpr qint64 kChunkSize = 512 * 1024;
    QByteArray buf;
    buf.resize(kChunkSize);

    QElapsedTimer uiThrottle;
    uiThrottle.start();

    while (!in.atEnd()) {
        if (job->cancelRequested.load()) {
            out.close();
            QFile::remove(dst);
            return false;
        }
        const qint64 n = in.read(buf.data(), kChunkSize);
        if (n < 0) {
            if (errorOut)
                *errorOut = QStringLiteral("Read error on %1: %2").arg(srcInfo.fileName(), in.errorString());
            out.close();
            QFile::remove(dst);
            return false;
        }
        if (n == 0)
            break;

        qint64 written = 0;
        while (written < n) {
            const qint64 w = out.write(buf.constData() + written, n - written);
            if (w < 0) {
                if (errorOut)
                    *errorOut = QStringLiteral("Write error on %1: %2").arg(QFileInfo(dst).fileName(), out.errorString());
                out.close();
                QFile::remove(dst);
                return false;
            }
            written += w;
        }

        bytesDone += n;
        if (uiThrottle.elapsed() >= 75) {
            uiThrottle.restart();
            if (!job->shownInDock && (totalBytes >= kLargeTransferThresholdBytes || job->wallTimer.elapsed() >= kSlowJobPromoteMs))
                promoteJobToDock(job);
            const qint64 elapsedMs = std::max<qint64>(1, QDateTime::currentMSecsSinceEpoch() - startMs);
            const qint64 bytesPerSec = (bytesDone * 1000) / elapsedMs;
            const qreal prog = totalBytes > 0 ? static_cast<qreal>(bytesDone) / static_cast<qreal>(totalBytes) : 0.0;
            updateJob(job->id, srcInfo.fileName(), prog, formatBytes(bytesPerSec) + QStringLiteral("/s"));
        }
    }

    out.flush();
    out.close();
    QFile::setPermissions(dst, srcInfo.permissions());
    return true;
}

bool FileOpsManager::transferItems(const std::shared_ptr<JobState>& job, const QStringList& sources,
    const QString& destDir, bool isMove, QStringList& createdPaths, QString* errorOut,
    QList<UndoPair>* transferredPairs, bool* outPkexecCancelled) {
    if (outPkexecCancelled)
        *outPkexecCancelled = false;
    const QString cleanDest = QDir::cleanPath(destDir);
    if (!QFileInfo(cleanDest).isDir()) {
        if (errorOut)
            *errorOut = QStringLiteral("Destination is not a directory: %1").arg(cleanDest);
        return false;
    }

    struct TopItem {
        QString src;
        QString dst;
        bool isDir;
        bool isSymlink;
    };

    QList<TopItem> items;
    QList<QPair<QString, QString>> copyDirs;
    QList<QPair<QString, QString>> copyFiles;
    qint64 totalBytes = 0;

    for (const QString& rawSrc : sources) {
        if (job->cancelRequested.load())
            return false;

        const QString src = QDir::cleanPath(rawSrc);
        const QFileInfo fi(src);
        if (!fi.exists() && !fi.isSymLink())
            continue;

        const bool isSym = fi.isSymLink();
        const bool isDir = !isSym && fi.isDir();

        // Guard against copying/moving a folder into itself or a subdirectory
        if (isDir && (cleanDest == src || cleanDest.startsWith(src + QLatin1Char('/')))) {
            if (errorOut)
                *errorOut = QStringLiteral("Cannot copy or move \"%1\" into itself.").arg(fi.fileName());
            return false;
        }

        if (isMove && QDir::cleanPath(fi.absolutePath()) == cleanDest)
            continue;

        QString dst = cleanDest + QLatin1Char('/') + fi.fileName();
        if (!isMove && QDir::cleanPath(fi.absolutePath()) == cleanDest) {
            dst = uniqueKeepBothPath(dst);
        } else if (QFileInfo::exists(dst) || QFileInfo(dst).isSymLink()) {
            const QString action = askConflictAction(job, src, dst, isDir);
            if (action == QLatin1String("cancel")) {
                job->cancelRequested.store(true);
                return false;
            }
            if (action == QLatin1String("skip"))
                continue;
            if (action == QLatin1String("keepBoth")) {
                dst = uniqueKeepBothPath(dst);
            } else if (action == QLatin1String("overwrite")) {
                if (src == dst)
                    continue;
                if (isDir && !QFileInfo(dst).isDir()) {
                    QFile::remove(dst);
                } else if (!isDir && QFileInfo(dst).isDir() && !QFileInfo(dst).isSymLink()) {
                    if (!TrashHelper::removeRecursivelyNoFollow(dst, errorOut))
                        return false;
                }
            }
        }

        items.append({ src, dst, isDir, isSym });
    }

    if (items.isEmpty())
        return true;

    QList<TopItem> fallbackCopyItems;
    for (const TopItem& item : items) {
        if (job->cancelRequested.load())
            return false;

        if (isMove) {
            // Fast atomic POSIX rename when same filesystem & destination doesn't already exist as dir merge
            const bool dstExists = QFileInfo::exists(item.dst) || QFileInfo(item.dst).isSymLink();
            if (!dstExists) {
                const QByteArray s = QFile::encodeName(item.src);
                const QByteArray d = QFile::encodeName(item.dst);
                if (std::rename(s.constData(), d.constData()) == 0) {
                    createdPaths.append(item.dst);
                    if (transferredPairs)
                        transferredPairs->append({ item.src, item.dst });
                    continue;
                }
                if (errno == EACCES || errno == EPERM) {
                    bool pkCancelled = false;
                    if (runPkexecCommand({ QStringLiteral("mv"), QStringLiteral("--"), item.src, item.dst }, &pkCancelled, errorOut)) {
                        createdPaths.append(item.dst);
                        if (transferredPairs)
                            transferredPairs->append({ item.src, item.dst });
                        continue;
                    }
                    if (pkCancelled) {
                        if (outPkexecCancelled)
                            *outPkexecCancelled = true;
                        return false;
                    }
                    return false;
                }
                if (errno != EXDEV) {
                    if (errorOut)
                        *errorOut = QStringLiteral("Failed to move %1").arg(QFileInfo(item.src).fileName());
                    return false;
                }
            } else if (!item.isDir) {
                QFile::remove(item.dst);
                const QByteArray s = QFile::encodeName(item.src);
                const QByteArray d = QFile::encodeName(item.dst);
                if (std::rename(s.constData(), d.constData()) == 0) {
                    createdPaths.append(item.dst);
                    if (transferredPairs)
                        transferredPairs->append({ item.src, item.dst });
                    continue;
                }
                if (errno == EACCES || errno == EPERM) {
                    bool pkCancelled = false;
                    if (runPkexecCommand({ QStringLiteral("mv"), QStringLiteral("-f"), QStringLiteral("--"), item.src, item.dst }, &pkCancelled, errorOut)) {
                        createdPaths.append(item.dst);
                        if (transferredPairs)
                            transferredPairs->append({ item.src, item.dst });
                        continue;
                    }
                    if (pkCancelled) {
                        if (outPkexecCancelled)
                            *outPkexecCancelled = true;
                        return false;
                    }
                    return false;
                }
                if (errno != EXDEV) {
                    if (errorOut)
                        *errorOut = QStringLiteral("Failed to move %1").arg(QFileInfo(item.src).fileName());
                    return false;
                }
            }
        }

        fallbackCopyItems.append(item);
        collectWorkTree(item.src, item.dst, copyDirs, copyFiles, totalBytes, job->cancelRequested);
    }

    if (job->cancelRequested.load())
        return false;

    if (!job->shownInDock && totalBytes >= kLargeTransferThresholdBytes)
        promoteJobToDock(job);

    auto runPrivilegedFallback = [&]() -> bool {
        for (const TopItem& item : std::as_const(fallbackCopyItems)) {
            if (job->cancelRequested.load())
                return false;
            bool pkCancelled = false;
            const QStringList args = isMove
                ? QStringList{ QStringLiteral("mv"), QStringLiteral("--"), item.src, item.dst }
                : QStringList{ QStringLiteral("cp"), QStringLiteral("-a"), QStringLiteral("--"), item.src, item.dst };
            if (!runPkexecCommand(args, &pkCancelled, errorOut)) {
                if (pkCancelled && outPkexecCancelled)
                    *outPkexecCancelled = true;
                return false;
            }
            createdPaths.append(item.dst);
            if (transferredPairs)
                transferredPairs->append({ item.src, item.dst });
        }
        updateJob(job->id, I18n::instance()->tr(QStringLiteral("ops_done")), 1.0, QString());
        return true;
    };

    for (const auto& dirPair : std::as_const(copyDirs)) {
        if (job->cancelRequested.load())
            return false;
        if (!QDir().mkpath(dirPair.second)) {
            if (!QFileInfo(cleanDest).isWritable() || errno == EACCES || errno == EPERM)
                return runPrivilegedFallback();
            if (errorOut)
                *errorOut = QStringLiteral("Failed to create folder %1").arg(dirPair.second);
            return false;
        }
    }

    qint64 bytesDone = 0;
    const qint64 startMs = QDateTime::currentMSecsSinceEpoch();
    for (int i = 0; i < copyFiles.size(); ++i) {
        if (job->cancelRequested.load())
            return false;
        const auto& pair = copyFiles.at(i);
        const QString fileName = QFileInfo(pair.first).fileName();
        if (totalBytes == 0) {
            updateJob(job->id, fileName, static_cast<qreal>(i + 1) / std::max(1, static_cast<int>(copyFiles.size())),
                QString());
        } else {
            updateJob(job->id, fileName, static_cast<qreal>(bytesDone) / static_cast<qreal>(totalBytes), QString());
        }

        int copyErrno = 0;
        if (!copyFileStreamed(job, pair.first, pair.second, bytesDone, totalBytes, startMs, errorOut, &copyErrno)) {
            if ((copyErrno == EACCES || copyErrno == EPERM || !QFileInfo(cleanDest).isWritable()) &&
                !fallbackCopyItems.isEmpty()) {
                return runPrivilegedFallback();
            }
            return false;
        }
    }

    for (const TopItem& item : fallbackCopyItems) {
        createdPaths.append(item.dst);
        if (transferredPairs)
            transferredPairs->append({ item.src, item.dst });
        if (isMove) {
            if (!TrashHelper::removeRecursivelyNoFollow(item.src, errorOut))
                return false;
        }
    }

    updateJob(job->id, I18n::instance()->tr(QStringLiteral("ops_done")), 1.0, QString());
    return true;
}

int FileOpsManager::copyFiles(const QStringList& sources, const QString& destDir) {
    if (sources.isEmpty() || destDir == QLatin1String("trash:///"))
        return -1;
    const auto* t = I18n::instance();
    const QString title = sources.size() == 1
                              ? t->arg1(QStringLiteral("ops_copying_one"), QFileInfo(sources.first()).fileName())
                              : t->arg1(QStringLiteral("ops_copying_many"), t->pluralItems(static_cast<int>(sources.size())));
    const auto job = createJob(title, false, false);
    const int jobId = job->id;

    m_pool.start([this, job, sources, destDir]() {
        QStringList created;
        QString err;
        bool pkCancelled = false;
        const bool ok = transferItems(job, sources, destDir, false, created, &err, nullptr, &pkCancelled);
        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled || pkCancelled);

        QMetaObject::invokeMethod(
            this,
            [this, job, ok, cancelled, pkCancelled, err, destDir, created]() {
                const auto* tr = I18n::instance();
                if (pkCancelled)
                    return;
                if (cancelled) {
                    emit toastMessage(tr->tr(QStringLiteral("toast_copy_cancel")));
                } else if (!ok) {
                    emit errorMessage(tr->tr(QStringLiteral("err_copy_failed")), err);
                } else if (!created.isEmpty()) {
                    UndoEntry entry;
                    entry.kind = UndoKind::Copy;
                    for (const QString& p : created)
                        entry.pairs.append({ p, {} });
                    pushUndo(std::move(entry));
                    emit operationCompleted(destDir, created);
                    if (!job->shownInDock.load()) {
                        const QString label = created.size() == 1
                            ? QFileInfo(created.first()).fileName()
                            : tr->pluralItems(static_cast<int>(created.size()));
                        emit toastMessage(tr->arg1(QStringLiteral("toast_pasted_done"), label));
                    }
                }
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::moveFiles(const QStringList& sources, const QString& destDir) {
    if (sources.isEmpty())
        return -1;
    if (destDir == QLatin1String("trash:///"))
        return trashFiles(sources);

    const QString cleanDest = QDir::cleanPath(destDir);
    bool anyToMove = false;
    for (const QString& rawSrc : sources) {
        const QString cleanSrc = QDir::cleanPath(rawSrc);
        if (QDir::cleanPath(QFileInfo(cleanSrc).absolutePath()) != cleanDest) {
            anyToMove = true;
            break;
        }
    }
    if (!anyToMove)
        return 0;

    const auto* t = I18n::instance();
    const QString title = sources.size() == 1
                              ? t->arg1(QStringLiteral("ops_moving_one"), QFileInfo(sources.first()).fileName())
                              : t->arg1(QStringLiteral("ops_moving_many"), t->pluralItems(static_cast<int>(sources.size())));
    const auto job = createJob(title, false, false);
    const int jobId = job->id;

    m_pool.start([this, job, sources, destDir]() {
        QStringList created;
        QList<UndoPair> movedPairs;
        QString err;
        bool pkCancelled = false;
        const bool ok = transferItems(job, sources, destDir, true, created, &err, &movedPairs, &pkCancelled);
        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled || pkCancelled);

        QMetaObject::invokeMethod(
            this,
            [this, job, ok, cancelled, pkCancelled, err, destDir, created, movedPairs]() {
                const auto* tr = I18n::instance();
                if (pkCancelled)
                    return;
                if (cancelled) {
                    emit toastMessage(tr->tr(QStringLiteral("toast_move_cancel")));
                } else if (!ok) {
                    emit errorMessage(tr->tr(QStringLiteral("err_move_failed")), err);
                } else if (!created.isEmpty()) {
                    if (!movedPairs.isEmpty())
                        pushUndo({ UndoKind::Move, movedPairs });
                    const QString cleanDest = QDir::cleanPath(destDir);
                    QStringList srcDirs;
                    for (const auto& pair : movedPairs) {
                        const QString p = QDir::cleanPath(QFileInfo(pair.first).absolutePath());
                        if (p != cleanDest && !srcDirs.contains(p))
                            srcDirs.append(p);
                    }
                    if (!srcDirs.isEmpty())
                        emit directoriesModified(srcDirs);
                    emit operationCompleted(destDir, created);
                    if (!job->shownInDock.load()) {
                        const QString label = created.size() == 1
                            ? QFileInfo(created.first()).fileName()
                            : tr->pluralItems(static_cast<int>(created.size()));
                        emit toastMessage(tr->arg1(QStringLiteral("toast_move_done"), label));
                    }
                }
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::duplicateFiles(const QStringList& paths) {
    if (paths.isEmpty())
        return -1;
    const auto* t = I18n::instance();
    const QString destDir = QFileInfo(paths.first()).absolutePath();
    const auto job = createJob(t->arg1(QStringLiteral("ops_duplicating"), t->pluralItems(static_cast<int>(paths.size()))), false, false);
    const int jobId = job->id;

    m_pool.start([this, job, paths, destDir]() {
        QStringList created;
        QString err;
        bool ok = true;
        qint64 bytesDone = 0;
        const qint64 startMs = QDateTime::currentMSecsSinceEpoch();

        for (int i = 0; i < paths.size(); ++i) {
            if (job->cancelRequested.load()) {
                ok = false;
                break;
            }
            const QString src = QDir::cleanPath(paths.at(i));
            const QString dst = uniqueKeepBothPath(src);
            QList<QPair<QString, QString>> dirs;
            QList<QPair<QString, QString>> files;
            qint64 totalBytes = 0;
            collectWorkTree(src, dst, dirs, files, totalBytes, job->cancelRequested);
            if (!job->shownInDock && totalBytes >= kLargeTransferThresholdBytes)
                promoteJobToDock(job);

            for (const auto& d : dirs) {
                if (!QDir().mkpath(d.second)) {
                    err = QStringLiteral("Failed to create folder %1").arg(d.second);
                    ok = false;
                    break;
                }
            }
            if (!ok)
                break;

            for (const auto& f : files) {
                if (!copyFileStreamed(job, f.first, f.second, bytesDone, std::max<qint64>(1, totalBytes), startMs, &err)) {
                    ok = false;
                    break;
                }
            }
            if (!ok)
                break;
            created.append(dst);
            updateJob(job->id, QFileInfo(dst).fileName(),
                static_cast<qreal>(i + 1) / static_cast<qreal>(paths.size()), QString());
        }

        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled);

        QMetaObject::invokeMethod(
            this,
            [this, ok, cancelled, err, destDir, created]() {
                const auto* tr = I18n::instance();
                if (!ok && !cancelled)
                    emit errorMessage(tr->tr(QStringLiteral("err_dup_failed")), err);
                else if (ok && !created.isEmpty()) {
                    UndoEntry entry;
                    entry.kind = UndoKind::Copy;
                    for (const QString& p : created)
                        entry.pairs.append({ p, {} });
                    pushUndo(std::move(entry));
                    emit operationCompleted(destDir, created);
                    emit toastMessage(tr->arg1(QStringLiteral("toast_dup_done"),
                        tr->pluralItems(static_cast<int>(created.size()))));
                }
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::trashFiles(const QStringList& paths) {
    if (paths.isEmpty())
        return -1;
    const auto* t = I18n::instance();
    const auto job = createJob(t->arg1(QStringLiteral("ops_trashing"), t->pluralItems(static_cast<int>(paths.size()))), false, false);
    const int jobId = job->id;
    const QString trashOverride = m_trashRootOverride;

    m_pool.start([this, job, paths, trashOverride]() {
        QString err;
        int trashedCount = 0;
        QList<UndoPair> trashedPairs;
        for (int i = 0; i < paths.size(); ++i) {
            if (job->cancelRequested.load())
                break;
            if (!job->shownInDock && job->wallTimer.elapsed() >= kSlowJobPromoteMs)
                promoteJobToDock(job);
            QString trashName;
            const QString cleanSrc = QDir::cleanPath(QFileInfo(paths.at(i)).absoluteFilePath());
            if (!TrashHelper::trashPath(paths.at(i), &err, trashOverride, &trashName))
                break;
            trashedPairs.append({ cleanSrc, trashName });
            ++trashedCount;
            updateJob(job->id, QFileInfo(paths.at(i)).fileName(),
                static_cast<qreal>(i + 1) / static_cast<qreal>(paths.size()), QString());
        }

        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled);

        QMetaObject::invokeMethod(
            this,
            [this, err, trashedCount, trashedPairs, cancelled]() {
                const auto* tr = I18n::instance();
                if (!trashedPairs.isEmpty()) {
                    pushUndo({ UndoKind::Trash, trashedPairs });
                    QStringList srcDirs;
                    for (const auto& pair : trashedPairs) {
                        const QString p = QDir::cleanPath(QFileInfo(pair.first).absolutePath());
                        if (!srcDirs.contains(p))
                            srcDirs.append(p);
                    }
                    if (!srcDirs.isEmpty())
                        emit directoriesModified(srcDirs);
                }
                emit trashChanged();
                if (!err.isEmpty() && !cancelled)
                    emit errorMessage(tr->tr(QStringLiteral("err_trash_failed")), err);
                else if (trashedCount > 0)
                    emit toastMessage(tr->arg1(QStringLiteral("toast_trash_done"), tr->pluralItems(trashedCount)));
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::deleteFilesPermanently(const QStringList& paths) {
    if (paths.isEmpty())
        return -1;
    const auto* t = I18n::instance();
    const auto job = createJob(t->arg1(QStringLiteral("ops_deleting"), t->pluralItems(static_cast<int>(paths.size()))), false, false);
    const int jobId = job->id;
    const QString trashRoot = m_trashRootOverride;
    const QString trashFilesPrefix = TrashHelper::filesDir(trashRoot) + QLatin1Char('/');

    m_pool.start([this, job, paths, trashRoot, trashFilesPrefix]() {
        QString err;
        int deletedCount = 0;
        bool touchedTrash = false;
        bool authCancelled = false;
        QStringList deletedDirs;

        for (int i = 0; i < paths.size(); ++i) {
            if (job->cancelRequested.load())
                break;
            if (!job->shownInDock && job->wallTimer.elapsed() >= kSlowJobPromoteMs)
                promoteJobToDock(job);
            const QString& p = paths.at(i);
            const QString parentDir = QDir::cleanPath(QFileInfo(p).absolutePath());
            bool ok = false;
            if (p.startsWith(trashFilesPrefix)) {
                touchedTrash = true;
                ok = TrashHelper::deleteItem(QFileInfo(p).fileName(), &err, trashRoot);
            } else {
                ok = TrashHelper::removeRecursivelyNoFollow(p, &err);
                if (!ok && (!QFileInfo(parentDir).isWritable() ||
                               err.contains(QLatin1String("permission"), Qt::CaseInsensitive) ||
                               err.contains(QLatin1String("not permitted"), Qt::CaseInsensitive))) {
                    bool pkCancelled = false;
                    QString pkErr;
                    if (runPkexecCommand({ QStringLiteral("rm"), QStringLiteral("-rf"), QStringLiteral("--"), p },
                            &pkCancelled, &pkErr)) {
                        ok = true;
                        err.clear();
                    } else if (pkCancelled) {
                        authCancelled = true;
                        err.clear();
                        break;
                    } else if (!pkErr.isEmpty()) {
                        err = pkErr;
                    }
                }
                if (ok && !deletedDirs.contains(parentDir))
                    deletedDirs.append(parentDir);
            }
            if (!ok)
                break;
            ++deletedCount;
            updateJob(job->id, QFileInfo(p).fileName(), static_cast<qreal>(i + 1) / static_cast<qreal>(paths.size()),
                QString());
        }

        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled || authCancelled);

        QMetaObject::invokeMethod(
            this,
            [this, err, deletedCount, touchedTrash, cancelled, authCancelled, deletedDirs]() {
                const auto* tr = I18n::instance();
                if (touchedTrash)
                    emit trashChanged();
                if (!deletedDirs.isEmpty())
                    emit directoriesModified(deletedDirs);
                if (!err.isEmpty() && !cancelled && !authCancelled)
                    emit errorMessage(tr->tr(QStringLiteral("err_del_failed")), err);
                else if (deletedCount > 0)
                    emit toastMessage(tr->arg1(QStringLiteral("toast_del_done"), tr->pluralItems(deletedCount)));
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::restoreTrashItems(const QStringList& trashNames) {
    if (trashNames.isEmpty())
        return -1;
    const auto* t = I18n::instance();
    const auto job = createJob(t->arg1(QStringLiteral("ops_restoring"), t->pluralItems(static_cast<int>(trashNames.size()))), false, false);
    const int jobId = job->id;
    const QString trashOverride = m_trashRootOverride;

    m_pool.start([this, job, trashNames, trashOverride]() {
        QString err;
        int restored = 0;
        for (int i = 0; i < trashNames.size(); ++i) {
            if (job->cancelRequested.load())
                break;
            if (!job->shownInDock && job->wallTimer.elapsed() >= kSlowJobPromoteMs)
                promoteJobToDock(job);
            if (!TrashHelper::restoreItem(trashNames.at(i), &err, trashOverride))
                break;
            ++restored;
            updateJob(job->id, trashNames.at(i), static_cast<qreal>(i + 1) / static_cast<qreal>(trashNames.size()),
                QString());
        }

        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled);

        QMetaObject::invokeMethod(
            this,
            [this, err, restored, cancelled]() {
                const auto* tr = I18n::instance();
                emit trashChanged();
                if (!err.isEmpty() && !cancelled)
                    emit errorMessage(tr->tr(QStringLiteral("err_restore_failed")), err);
                else if (restored > 0)
                    emit toastMessage(tr->arg1(QStringLiteral("toast_restore_done"), tr->pluralItems(restored)));
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::emptyTrash() {
    const auto job = createJob(I18n::instance()->tr(QStringLiteral("ops_emptying_trash")), true, false);
    const int jobId = job->id;
    const QString trashOverride = m_trashRootOverride;

    m_pool.start([this, job, trashOverride]() {
        QString err;
        const bool ok = TrashHelper::emptyTrash(&err, trashOverride);
        finishJob(job->id, false);

        QMetaObject::invokeMethod(
            this,
            [this, ok, err]() {
                const auto* tr = I18n::instance();
                emit trashChanged();
                if (!ok)
                    emit errorMessage(tr->tr(QStringLiteral("err_empty_trash_failed")), err);
                else
                    emit toastMessage(tr->tr(QStringLiteral("toast_trash_emptied")));
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::compressFiles(
    const QStringList& sources, const QString& destArchivePath, const QString& format, const QString& password, bool encryptNames) {
    if (sources.isEmpty() || destArchivePath.trimmed().isEmpty())
        return -1;

    QString targetArchive = QDir::cleanPath(destArchivePath);
    if (QFileInfo::exists(targetArchive) || QFileInfo(targetArchive).isSymLink())
        targetArchive = uniqueKeepBothPath(targetArchive);

    qint64 quickBytes = 0;
    for (const QString& s : sources) {
        const QFileInfo fi(s);
        if (fi.isFile())
            quickBytes += std::max<qint64>(0, fi.size());
    }

    const QString archiveName = QFileInfo(targetArchive).fileName();
    const QString destDir = QFileInfo(targetArchive).absolutePath();
    const auto* t = I18n::instance();
    const auto job = createJob(t->arg1(QStringLiteral("ops_compressing"), archiveName), false,
        quickBytes >= kLargeTransferThresholdBytes);
    const int jobId = job->id;

    m_pool.start([this, job, sources, targetArchive, destDir, archiveName, format, password, encryptNames]() {
        const qint64 startMs = QDateTime::currentMSecsSinceEpoch();
        QElapsedTimer uiThrottle;
        uiThrottle.start();
        QString err;

        const bool ok = ArchiveHelper::compressFiles(
            sources, targetArchive, format, password, encryptNames, job->cancelRequested,
            [this, job, startMs, &uiThrottle](const QString& currentName, qreal progress, qint64 done, qint64 total) {
                if (!job->shownInDock && (total >= kLargeTransferThresholdBytes || job->wallTimer.elapsed() >= kSlowJobPromoteMs))
                    promoteJobToDock(job);
                if (uiThrottle.elapsed() >= 75 || progress >= 1.0) {
                    uiThrottle.restart();
                    QString speedStr;
                    if (total > 1024) {
                        const qint64 elapsedMs = std::max<qint64>(1, QDateTime::currentMSecsSinceEpoch() - startMs);
                        const qint64 bps = (done * 1000) / elapsedMs;
                        speedStr = formatBytes(bps) + QStringLiteral("/s");
                    }
                    updateJob(job->id, QFileInfo(currentName).fileName(), progress, speedStr);
                }
            },
            &err);

        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled);

        QMetaObject::invokeMethod(
            this,
            [this, job, ok, cancelled, err, destDir, targetArchive, archiveName]() {
                const auto* tr = I18n::instance();
                if (cancelled) {
                    emit toastMessage(tr->tr(QStringLiteral("toast_compress_cancel")));
                } else if (!ok) {
                    emit errorMessage(tr->tr(QStringLiteral("err_compress_failed")), err);
                } else {
                    emit directoriesModified({ destDir });
                    emit operationCompleted(destDir, { targetArchive });
                    if (!job->shownInDock.load())
                        emit toastMessage(tr->arg1(QStringLiteral("toast_compress_done"), archiveName));
                }
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

int FileOpsManager::extractArchive(
    const QString& archivePath, const QString& destDir, const QString& password, const QString& innerSubPath) {
    return startExtractJob(archivePath, destDir, password, innerSubPath, {});
}

int FileOpsManager::extractArchiveEntries(
    const QString& archivePath, const QStringList& innerPaths, const QString& destDir, const QString& password) {
    return startExtractJob(archivePath, destDir, password, QString(), innerPaths);
}

int FileOpsManager::startExtractJob(const QString& archivePath, const QString& destDir, const QString& password,
    const QString& innerSubPath, const QStringList& innerPaths) {
    if (archivePath.trimmed().isEmpty() || destDir.trimmed().isEmpty())
        return -1;

    const QString cleanArchive = QDir::cleanPath(archivePath);
    const QString cleanDest = QDir::cleanPath(destDir);
    const QString effectivePassword =
        password.isEmpty() ? ArchiveHelper::archivePassword(cleanArchive) : password;
    if (!password.isEmpty())
        ArchiveHelper::setArchivePassword(cleanArchive, password);

    const QFileInfo arcInfo(cleanArchive);
    const QString archiveName = arcInfo.fileName();
    const bool largeArchive = innerPaths.isEmpty() && arcInfo.size() >= kLargeArchiveThresholdBytes;
    const auto* t = I18n::instance();
    const auto job = createJob(t->arg1(QStringLiteral("ops_extracting"), archiveName), false, largeArchive);
    const int jobId = job->id;

    m_pool.start([this, job, cleanArchive, cleanDest, effectivePassword, innerSubPath, innerPaths]() {
        const qint64 startMs = QDateTime::currentMSecsSinceEpoch();
        QElapsedTimer uiThrottle;
        uiThrottle.start();
        bool needsPassword = false;
        QString err;

        auto progressCb = [this, job, startMs, &uiThrottle](const QString& currentName, qreal progress, qint64 done, qint64 total) {
            if (!job->shownInDock.load() && (total >= kLargeTransferThresholdBytes || job->wallTimer.elapsed() >= kSlowJobPromoteMs))
                promoteJobToDock(job);
            if (uiThrottle.elapsed() >= 75 || progress >= 1.0) {
                uiThrottle.restart();
                QString speedStr;
                if (total > 1024) {
                    const qint64 elapsedMs = std::max<qint64>(1, QDateTime::currentMSecsSinceEpoch() - startMs);
                    const qint64 bps = (done * 1000) / elapsedMs;
                    speedStr = formatBytes(bps) + QStringLiteral("/s");
                }
                updateJob(job->id, QFileInfo(currentName).fileName(), progress, speedStr);
            }
        };
        auto conflictCb = [this, job, cleanArchive](const QString& norm, const QString& dstPath, bool isDir) {
            return askConflictAction(job, norm, dstPath, isDir, QFileInfo(cleanArchive).fileName());
        };

        const bool ok = innerPaths.isEmpty()
            ? ArchiveHelper::extractArchive(cleanArchive, cleanDest, effectivePassword, innerSubPath,
                  job->cancelRequested, progressCb, conflictCb, &needsPassword, &err)
            : ArchiveHelper::extractArchiveEntries(cleanArchive, innerPaths, cleanDest, effectivePassword,
                  job->cancelRequested, progressCb, conflictCb, &needsPassword, &err);

        const bool cancelled = job->cancelRequested.load();
        finishJob(job->id, cancelled);

        QMetaObject::invokeMethod(
            this,
            [this, job, ok, cancelled, needsPassword, err, cleanArchive, cleanDest, innerSubPath]() {
                const auto* tr = I18n::instance();
                if (cancelled) {
                    emit toastMessage(tr->tr(QStringLiteral("toast_extract_cancel")));
                } else if (needsPassword) {
                    ArchiveHelper::clearArchivePassword(cleanArchive);
                    emit archivePasswordRequired(cleanArchive, cleanDest, innerSubPath);
                } else if (!ok) {
                    emit errorMessage(tr->tr(QStringLiteral("err_extract_failed")), err);
                } else {
                    emit directoriesModified({ cleanDest });
                    emit operationCompleted(cleanDest, {});
                    if (!job->shownInDock.load())
                        emit toastMessage(tr->tr(QStringLiteral("toast_extract_done")));
                }
            },
            Qt::QueuedConnection);
    });

    return jobId;
}

QString FileOpsManager::createFolder(const QString& parentDir, const QString& name) {
    const auto* tr = I18n::instance();
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty() || cleanName.contains(QLatin1Char('/')) || cleanName == QLatin1String(".") ||
        cleanName == QLatin1String("..")) {
        emit errorMessage(tr->tr(QStringLiteral("err_invalid_name")), tr->tr(QStringLiteral("err_invalid_name_body")));
        return {};
    }

    const QString fullPath = QDir::cleanPath(QDir::cleanPath(parentDir) + QLatin1Char('/') + cleanName);
    if (QFileInfo::exists(fullPath)) {
        emit errorMessage(tr->tr(QStringLiteral("err_exists_title")),
            tr->arg1(QStringLiteral("err_exists_body"), cleanName));
        return {};
    }

    if (!QDir(parentDir).mkdir(cleanName)) {
        if (!QFileInfo(parentDir).isWritable()) {
            bool pkCancelled = false;
            QString pkErr;
            if (runPkexecCommand({ QStringLiteral("mkdir"), QStringLiteral("-p"), QStringLiteral("--"), fullPath },
                    &pkCancelled, &pkErr)) {
                pushUndo({ UndoKind::CreateFolder, { { fullPath, {} } } });
                emit operationCompleted(parentDir, { fullPath });
                emit toastMessage(tr->arg1(QStringLiteral("toast_created_folder"), cleanName));
                return fullPath;
            }
            if (pkCancelled)
                return {};
            emit errorMessage(tr->tr(QStringLiteral("err_mkdir_failed")), pkErr.isEmpty() ? cleanName : pkErr);
            return {};
        }
        emit errorMessage(tr->tr(QStringLiteral("err_mkdir_failed")), cleanName);
        return {};
    }

    pushUndo({ UndoKind::CreateFolder, { { fullPath, {} } } });
    emit operationCompleted(parentDir, { fullPath });
    emit toastMessage(tr->arg1(QStringLiteral("toast_created_folder"), cleanName));
    return fullPath;
}

QString FileOpsManager::createFile(const QString& parentDir, const QString& name) {
    const auto* tr = I18n::instance();
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty() || cleanName.contains(QLatin1Char('/')) || cleanName == QLatin1String(".") ||
        cleanName == QLatin1String("..")) {
        emit errorMessage(tr->tr(QStringLiteral("err_invalid_name")), tr->tr(QStringLiteral("err_invalid_name_body")));
        return {};
    }

    const QString fullPath = QDir::cleanPath(QDir::cleanPath(parentDir) + QLatin1Char('/') + cleanName);
    if (QFileInfo::exists(fullPath)) {
        emit errorMessage(tr->tr(QStringLiteral("err_exists_title")),
            tr->arg1(QStringLiteral("err_exists_body"), cleanName));
        return {};
    }

    QFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (!QFileInfo(parentDir).isWritable() || file.error() == QFileDevice::PermissionsError) {
            bool pkCancelled = false;
            QString pkErr;
            if (runPkexecCommand({ QStringLiteral("touch"), QStringLiteral("--"), fullPath }, &pkCancelled, &pkErr)) {
                pushUndo({ UndoKind::CreateFile, { { fullPath, {} } } });
                emit operationCompleted(parentDir, { fullPath });
                emit toastMessage(tr->arg1(QStringLiteral("toast_created_file"), cleanName));
                return fullPath;
            }
            if (pkCancelled)
                return {};
            emit errorMessage(tr->tr(QStringLiteral("err_mkfile_failed")),
                pkErr.isEmpty() ? file.errorString() : pkErr);
            return {};
        }
        emit errorMessage(tr->tr(QStringLiteral("err_mkfile_failed")), file.errorString());
        return {};
    }
    file.close();

    pushUndo({ UndoKind::CreateFile, { { fullPath, {} } } });
    emit operationCompleted(parentDir, { fullPath });
    emit toastMessage(tr->arg1(QStringLiteral("toast_created_file"), cleanName));
    return fullPath;
}

QString FileOpsManager::renameItem(const QString& path, const QString& newName) {
    const auto* tr = I18n::instance();
    const QString cleanName = newName.trimmed();
    if (cleanName.isEmpty() || cleanName.contains(QLatin1Char('/')) || cleanName == QLatin1String(".") ||
        cleanName == QLatin1String("..")) {
        emit errorMessage(tr->tr(QStringLiteral("err_invalid_name")), tr->tr(QStringLiteral("err_invalid_name_body")));
        return {};
    }

    const QString cleanPath = QDir::cleanPath(path);
    const QFileInfo fi(cleanPath);
    if (!fi.exists() && !fi.isSymLink())
        return {};
    if (fi.fileName() == cleanName)
        return cleanPath;

    const QString target = QDir::cleanPath(fi.absolutePath() + QLatin1Char('/') + cleanName);
    if (QFileInfo::exists(target) || QFileInfo(target).isSymLink()) {
        emit errorMessage(tr->tr(QStringLiteral("err_exists_title")),
            tr->arg1(QStringLiteral("err_exists_body"), cleanName));
        return {};
    }

    const QByteArray oldNative = QFile::encodeName(cleanPath);
    const QByteArray newNative = QFile::encodeName(target);
    if (std::rename(oldNative.constData(), newNative.constData()) != 0) {
        if (errno == EACCES || errno == EPERM || !QFileInfo(fi.absolutePath()).isWritable()) {
            bool pkCancelled = false;
            QString pkErr;
            if (runPkexecCommand({ QStringLiteral("mv"), QStringLiteral("-n"), QStringLiteral("--"), cleanPath, target },
                    &pkCancelled, &pkErr)) {
                pushUndo({ UndoKind::Rename, { { cleanPath, target } } });
                emit operationCompleted(fi.absolutePath(), { target });
                emit toastMessage(tr->arg1(QStringLiteral("toast_renamed"), cleanName));
                return target;
            }
            if (pkCancelled)
                return {};
            emit errorMessage(tr->tr(QStringLiteral("err_rename_failed")),
                pkErr.isEmpty() ? tr->arg2(QStringLiteral("err_rename_body"), fi.fileName(), cleanName) : pkErr);
            return {};
        }
        emit errorMessage(tr->tr(QStringLiteral("err_rename_failed")),
            tr->arg2(QStringLiteral("err_rename_body"), fi.fileName(), cleanName));
        return {};
    }

    pushUndo({ UndoKind::Rename, { { cleanPath, target } } });
    emit operationCompleted(fi.absolutePath(), { target });
    emit toastMessage(tr->arg1(QStringLiteral("toast_renamed"), cleanName));
    return target;
}

bool FileOpsManager::batchRename(const QVariantList& renamePairs) {
    const auto* tr = I18n::instance();
    if (renamePairs.isEmpty())
        return false;

    QList<QPair<QString, QString>> rawPairs;
    QSet<QString> dstSet;
    for (const QVariant& item : renamePairs) {
        const QVariantMap map = item.toMap();
        const QString rawPath = map.contains(QLatin1String("oldPath"))
            ? map.value(QLatin1String("oldPath")).toString()
            : map.value(QLatin1String("path")).toString();
        const QString cleanPath = QDir::cleanPath(rawPath);
        const QString cleanName = map.value(QLatin1String("newName")).toString().trimmed();
        if (cleanPath.isEmpty() || cleanName.isEmpty() || cleanName.contains(QLatin1Char('/')) ||
            cleanName == QLatin1String(".") || cleanName == QLatin1String("..")) {
            emit errorMessage(tr->tr(QStringLiteral("err_invalid_name")),
                tr->tr(QStringLiteral("err_invalid_name_body")));
            return false;
        }
        const QFileInfo fi(cleanPath);
        if (!fi.exists() && !fi.isSymLink())
            continue;
        const QString dst = QDir::cleanPath(fi.absolutePath() + QLatin1Char('/') + cleanName);
        if (cleanPath == dst)
            continue;
        if (dstSet.contains(dst)) {
            emit errorMessage(tr->tr(QStringLiteral("err_exists_title")),
                tr->arg1(QStringLiteral("err_exists_body"), cleanName));
            return false;
        }
        dstSet.insert(dst);
        rawPairs.append({ cleanPath, dst });
    }

    if (rawPairs.isEmpty())
        return true;

    QString err;
    bool cancelled = false;
    if (!executeTwoPhaseRenames(rawPairs, &err, &cancelled)) {
        if (!cancelled) {
            emit errorMessage(tr->tr(QStringLiteral("err_rename_failed")),
                err.isEmpty() ? tr->tr(QStringLiteral("err_rename_failed")) : err);
        }
        return false;
    }

    QList<UndoPair> undoPairs;
    QStringList affectedDirs;
    QStringList createdPaths;
    for (const auto& pair : std::as_const(rawPairs)) {
        undoPairs.append({ pair.first, pair.second });
        createdPaths.append(pair.second);
        const QString dir = QDir::cleanPath(QFileInfo(pair.second).absolutePath());
        if (!affectedDirs.contains(dir))
            affectedDirs.append(dir);
    }

    pushUndo({ UndoKind::Rename, std::move(undoPairs) });
    if (!affectedDirs.isEmpty()) {
        emit directoriesModified(affectedDirs);
        emit operationCompleted(affectedDirs.first(), createdPaths);
    }
    emit toastMessage(tr->arg1(QStringLiteral("toast_batch_renamed"), tr->pluralItems(static_cast<int>(rawPairs.size()))));
    return true;
}

QString FileOpsManager::createSymlink(const QString& targetPath, const QString& destDir) {
    const auto* tr = I18n::instance();
    const QString cleanTarget = QDir::cleanPath(targetPath);
    const QFileInfo fi(cleanTarget);
    if (!fi.exists() && !fi.isSymLink())
        return {};

    const QString targetParent = QDir::cleanPath(fi.absolutePath());
    const QString cleanDest = destDir.trimmed().isEmpty() ? targetParent : QDir::cleanPath(destDir);
    const bool sameDir = (cleanDest == targetParent);
    const QString linkPath = uniqueSymlinkPath(cleanDest, fi.fileName(), fi.isDir(), sameDir);

    const QByteArray targetNative = QFile::encodeName(cleanTarget);
    const QByteArray linkNative = QFile::encodeName(linkPath);
    if (::symlink(targetNative.constData(), linkNative.constData()) != 0) {
        if (errno == EACCES || errno == EPERM || !QFileInfo(cleanDest).isWritable()) {
            bool pkCancelled = false;
            QString pkErr;
            if (!runPkexecCommand({ QStringLiteral("ln"), QStringLiteral("-s"), QStringLiteral("--"),
                                      cleanTarget, linkPath },
                    &pkCancelled, &pkErr)) {
                if (!pkCancelled) {
                    emit errorMessage(tr->tr(QStringLiteral("err_mkfile_failed")),
                        pkErr.isEmpty() ? QString::fromLocal8Bit(strerror(errno)) : pkErr);
                }
                return {};
            }
        } else {
            emit errorMessage(tr->tr(QStringLiteral("err_mkfile_failed")), QString::fromLocal8Bit(strerror(errno)));
            return {};
        }
    }

    pushUndo({ UndoKind::CreateFile, { { linkPath, {} } } });
    emit operationCompleted(cleanDest, { linkPath });
    emit toastMessage(tr->arg1(QStringLiteral("toast_symlink_created"), QFileInfo(linkPath).fileName()));
    return linkPath;
}

int FileOpsManager::createSymlinks(const QStringList& targetPaths, const QString& destDir) {
    const auto* tr = I18n::instance();
    if (targetPaths.isEmpty())
        return 0;

    const QString fallbackParent = QDir::cleanPath(QFileInfo(targetPaths.first()).absolutePath());
    const QString cleanDest = destDir.trimmed().isEmpty() ? fallbackParent : QDir::cleanPath(destDir);
    const bool destWritable = QFileInfo(cleanDest).isWritable();

    QList<QPair<QString, QString>> linkSpecs;
    for (const QString& raw : targetPaths) {
        const QString cleanTarget = QDir::cleanPath(raw);
        const QFileInfo fi(cleanTarget);
        if (!fi.exists() && !fi.isSymLink())
            continue;
        const bool sameDir = (cleanDest == QDir::cleanPath(fi.absolutePath()));
        const bool isDir = fi.isDir();
        QString candidate = uniqueSymlinkPath(cleanDest, fi.fileName(), isDir, sameDir);
        // Ensure uniqueness within the same batch too
        while (std::any_of(linkSpecs.cbegin(), linkSpecs.cend(),
                   [&candidate](const auto& pair) { return pair.second == candidate; })) {
            const QFileInfo cfi(candidate);
            candidate = uniqueSymlinkPath(cleanDest, cfi.fileName(), isDir, true);
        }
        linkSpecs.append({ cleanTarget, candidate });
    }
    if (linkSpecs.isEmpty())
        return 0;

    QList<UndoPair> undoPairs;
    QStringList createdLinks;
    QList<QPair<QString, QString>> pendingPkexec;

    if (!destWritable) {
        pendingPkexec = linkSpecs;
    } else {
        for (int i = 0; i < linkSpecs.size(); ++i) {
            const auto& spec = linkSpecs.at(i);
            const QByteArray a = QFile::encodeName(spec.first);
            const QByteArray b = QFile::encodeName(spec.second);
            if (::symlink(a.constData(), b.constData()) == 0) {
                undoPairs.append({ spec.second, {} });
                createdLinks.append(spec.second);
            } else if (errno == EACCES || errno == EPERM) {
                for (int j = i; j < linkSpecs.size(); ++j)
                    pendingPkexec.append(linkSpecs.at(j));
                break;
            } else {
                emit errorMessage(tr->tr(QStringLiteral("err_mkfile_failed")), QString::fromLocal8Bit(strerror(errno)));
                break;
            }
        }
    }

    if (!pendingPkexec.isEmpty()) {
        QStringList args;
        for (const auto& spec : std::as_const(pendingPkexec))
            args << spec.first << spec.second;
        QStringList cmd = {
            QStringLiteral("sh"),
            QStringLiteral("-c"),
            QStringLiteral("set -e; while [ \"$#\" -ge 2 ]; do ln -s -- \"$1\" \"$2\"; shift 2; done"),
            QStringLiteral("nest-symlinks"),
        };
        cmd.append(args);
        bool pkCancelled = false;
        QString pkErr;
        if (runPkexecCommand(cmd, &pkCancelled, &pkErr)) {
            for (const auto& spec : std::as_const(pendingPkexec)) {
                undoPairs.append({ spec.second, {} });
                createdLinks.append(spec.second);
            }
        } else if (!pkCancelled) {
            emit errorMessage(tr->tr(QStringLiteral("err_mkfile_failed")),
                pkErr.isEmpty() ? tr->tr(QStringLiteral("err_mkfile_failed")) : pkErr);
        }
    }

    if (createdLinks.isEmpty())
        return 0;

    pushUndo({ UndoKind::CreateFile, std::move(undoPairs) });
    emit operationCompleted(cleanDest, createdLinks);
    if (createdLinks.size() == 1) {
        emit toastMessage(tr->arg1(QStringLiteral("toast_symlink_created"), QFileInfo(createdLinks.first()).fileName()));
    } else {
        emit toastMessage(tr->arg1(QStringLiteral("toast_symlink_created"), tr->pluralItems(createdLinks.size())));
    }
    return static_cast<int>(createdLinks.size());
}

void FileOpsManager::pushUndo(UndoEntry entry) {
    if (entry.pairs.isEmpty())
        return;
    m_undoStack.append(std::move(entry));
    while (m_undoStack.size() > 50)
        m_undoStack.removeFirst();
    m_redoStack.clear();
    emit historyChanged();
}

bool FileOpsManager::movePathAtomicOrCopy(const QString& src, const QString& dst, QString* errorOut) {
    const QString cleanSrc = QDir::cleanPath(src);
    const QString cleanDst = QDir::cleanPath(dst);
    const QFileInfo srcFi(cleanSrc);
    if (!srcFi.exists() && !srcFi.isSymLink()) {
        if (errorOut)
            *errorOut = srcFi.fileName();
        return false;
    }
    if (QFileInfo::exists(cleanDst) || QFileInfo(cleanDst).isSymLink()) {
        if (errorOut)
            *errorOut = QFileInfo(cleanDst).fileName();
        return false;
    }
    const QString dstParent = QFileInfo(cleanDst).absolutePath();
    if (!QDir().mkpath(dstParent)) {
        if (errorOut)
            *errorOut = dstParent;
        return false;
    }
    const QByteArray sNative = QFile::encodeName(cleanSrc);
    const QByteArray dNative = QFile::encodeName(cleanDst);
    if (std::rename(sNative.constData(), dNative.constData()) == 0)
        return true;
    if (errno == EXDEV) {
        if (TrashHelper::copyRecursivelyNoFollow(cleanSrc, cleanDst, errorOut) &&
            TrashHelper::removeRecursivelyNoFollow(cleanSrc, errorOut)) {
            return true;
        }
        TrashHelper::removeRecursivelyNoFollow(cleanDst, nullptr);
        return false;
    }
    if (errorOut)
        *errorOut = srcFi.fileName();
    return false;
}

QString FileOpsManager::undoActionLabel(UndoKind kind) {
    const auto* tr = I18n::instance();
    switch (kind) {
    case UndoKind::Rename:
        return tr->tr(QStringLiteral("undo_rename"));
    case UndoKind::Move:
        return tr->tr(QStringLiteral("undo_move"));
    case UndoKind::Copy:
        return tr->tr(QStringLiteral("undo_copy"));
    case UndoKind::Trash:
        return tr->tr(QStringLiteral("undo_trash"));
    case UndoKind::CreateFolder:
    case UndoKind::CreateFile:
        return tr->tr(QStringLiteral("undo_create"));
    }
    return {};
}

void FileOpsManager::undo() {
    if (m_undoStack.isEmpty())
        return;

    UndoEntry entry = m_undoStack.takeLast();
    QString err;
    QStringList affectedDirs;
    auto addAffectedDir = [&](const QString& path) {
        const QString p = QDir::cleanPath(QFileInfo(path).absolutePath());
        if (!affectedDirs.contains(p))
            affectedDirs.append(p);
    };
    QStringList restoredForSelection;
    QString selectTargetDir;
    bool touchedTrash = false;
    bool ok = true;
    bool authCancelled = false;

    if (entry.kind == UndoKind::Rename && entry.pairs.size() >= 2) {
        QList<QPair<QString, QString>> revPairs;
        for (int i = static_cast<int>(entry.pairs.size()) - 1; i >= 0; --i)
            revPairs.append({ entry.pairs.at(i).second, entry.pairs.at(i).first });
        ok = executeTwoPhaseRenames(revPairs, &err, &authCancelled);
        if (ok) {
            for (const auto& pair : std::as_const(entry.pairs)) {
                addAffectedDir(pair.second);
                const QString dstDir = QDir::cleanPath(QFileInfo(pair.first).absolutePath());
                addAffectedDir(pair.first);
                if (selectTargetDir.isEmpty())
                    selectTargetDir = dstDir;
                if (dstDir == selectTargetDir)
                    restoredForSelection.append(pair.first);
            }
        }
    } else {
        for (int i = static_cast<int>(entry.pairs.size()) - 1; i >= 0; --i) {
            UndoPair& pair = entry.pairs[i];
            switch (entry.kind) {
            case UndoKind::Rename:
            case UndoKind::Move:
                if (!movePathAtomicOrCopy(pair.second, pair.first, &err)) {
                    ok = false;
                } else {
                    addAffectedDir(pair.second);
                    const QString dstDir = QDir::cleanPath(QFileInfo(pair.first).absolutePath());
                    addAffectedDir(pair.first);
                    if (selectTargetDir.isEmpty())
                        selectTargetDir = dstDir;
                    if (dstDir == selectTargetDir)
                        restoredForSelection.append(pair.first);
                }
                break;
            case UndoKind::Copy:
            case UndoKind::CreateFolder:
            case UndoKind::CreateFile: {
                QString trashName;
                if (!TrashHelper::trashPath(pair.first, &err, m_trashRootOverride, &trashName)) {
                    ok = false;
                } else {
                    pair.second = trashName;
                    touchedTrash = true;
                    addAffectedDir(pair.first);
                }
                break;
            }
            case UndoKind::Trash: {
                QString restoredPath;
                if (!TrashHelper::restoreItem(pair.second, &err, m_trashRootOverride, &restoredPath)) {
                    ok = false;
                } else {
                    pair.first = restoredPath;
                    touchedTrash = true;
                    const QString dstDir = QDir::cleanPath(QFileInfo(restoredPath).absolutePath());
                    addAffectedDir(restoredPath);
                    if (selectTargetDir.isEmpty())
                        selectTargetDir = dstDir;
                    if (dstDir == selectTargetDir)
                        restoredForSelection.append(restoredPath);
                }
                break;
            }
            }
            if (!ok)
                break;
        }
    }

    if (touchedTrash)
        emit trashChanged();
    if (!affectedDirs.isEmpty())
        emit directoriesModified(affectedDirs);

    if (!ok) {
        emit historyChanged();
        if (!authCancelled) {
            emit errorMessage(I18n::instance()->tr(QStringLiteral("err_title")),
                I18n::instance()->arg1(QStringLiteral("err_undo_failed"), err));
        }
        return;
    }

    m_redoStack.append(entry);
    emit historyChanged();
    if (!selectTargetDir.isEmpty() && !restoredForSelection.isEmpty())
        emit operationCompleted(selectTargetDir, restoredForSelection);
    emit toastMessage(I18n::instance()->arg1(QStringLiteral("toast_undone"), undoActionLabel(entry.kind)));
}

void FileOpsManager::redo() {
    if (m_redoStack.isEmpty())
        return;

    UndoEntry entry = m_redoStack.takeLast();
    QString err;
    QStringList affectedDirs;
    auto addAffectedDir = [&](const QString& path) {
        const QString p = QDir::cleanPath(QFileInfo(path).absolutePath());
        if (!affectedDirs.contains(p))
            affectedDirs.append(p);
    };
    QStringList createdForSelection;
    QString selectTargetDir;
    bool touchedTrash = false;
    bool ok = true;
    bool authCancelled = false;

    if (entry.kind == UndoKind::Rename && entry.pairs.size() >= 2) {
        QList<QPair<QString, QString>> fwdPairs;
        for (const auto& pair : std::as_const(entry.pairs))
            fwdPairs.append({ pair.first, pair.second });
        ok = executeTwoPhaseRenames(fwdPairs, &err, &authCancelled);
        if (ok) {
            for (const auto& pair : std::as_const(entry.pairs)) {
                addAffectedDir(pair.first);
                const QString dstDir = QDir::cleanPath(QFileInfo(pair.second).absolutePath());
                addAffectedDir(pair.second);
                if (selectTargetDir.isEmpty())
                    selectTargetDir = dstDir;
                if (dstDir == selectTargetDir)
                    createdForSelection.append(pair.second);
            }
        }
    } else {
        for (int i = 0; i < entry.pairs.size(); ++i) {
            UndoPair& pair = entry.pairs[i];
            switch (entry.kind) {
            case UndoKind::Rename:
            case UndoKind::Move:
                if (!movePathAtomicOrCopy(pair.first, pair.second, &err)) {
                    ok = false;
                } else {
                    addAffectedDir(pair.first);
                    const QString dstDir = QDir::cleanPath(QFileInfo(pair.second).absolutePath());
                    addAffectedDir(pair.second);
                    if (selectTargetDir.isEmpty())
                        selectTargetDir = dstDir;
                    if (dstDir == selectTargetDir)
                        createdForSelection.append(pair.second);
                }
                break;
            case UndoKind::Copy:
            case UndoKind::CreateFolder:
            case UndoKind::CreateFile: {
                QString restoredPath;
                if (!TrashHelper::restoreItem(pair.second, &err, m_trashRootOverride, &restoredPath)) {
                    ok = false;
                } else {
                    pair.first = restoredPath;
                    pair.second.clear();
                    touchedTrash = true;
                    const QString dstDir = QDir::cleanPath(QFileInfo(restoredPath).absolutePath());
                    addAffectedDir(restoredPath);
                    if (selectTargetDir.isEmpty())
                        selectTargetDir = dstDir;
                    if (dstDir == selectTargetDir)
                        createdForSelection.append(restoredPath);
                }
                break;
            }
            case UndoKind::Trash: {
                QString newTrashName;
                if (!TrashHelper::trashPath(pair.first, &err, m_trashRootOverride, &newTrashName)) {
                    ok = false;
                } else {
                    pair.second = newTrashName;
                    touchedTrash = true;
                    addAffectedDir(pair.first);
                }
                break;
            }
            }
            if (!ok)
                break;
        }
    }

    if (touchedTrash)
        emit trashChanged();
    if (!affectedDirs.isEmpty())
        emit directoriesModified(affectedDirs);

    if (!ok) {
        emit historyChanged();
        if (!authCancelled) {
            emit errorMessage(I18n::instance()->tr(QStringLiteral("err_title")),
                I18n::instance()->arg1(QStringLiteral("err_redo_failed"), err));
        }
        return;
    }

    m_undoStack.append(entry);
    emit historyChanged();
    if (!selectTargetDir.isEmpty() && !createdForSelection.isEmpty())
        emit operationCompleted(selectTargetDir, createdForSelection);
    emit toastMessage(I18n::instance()->arg1(QStringLiteral("toast_redone"), undoActionLabel(entry.kind)));
}

} // namespace nest::core
