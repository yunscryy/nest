#include "archivehelper.hpp"

#include <qcryptographichash.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qhash.h>
#include <qmutex.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qsavefile.h>
#include <qset.h>
#include <qstandardpaths.h>
#include <qtemporarydir.h>

#ifdef NEST_HAS_LIBARCHIVE
#include <archive.h>
#include <archive_entry.h>
#endif

#include <algorithm>
#include <array>
#include <memory>

#include "i18n.hpp"

namespace nest::core {

namespace {

QMutex& passMutex() {
    static QMutex m;
    return m;
}

QHash<QString, QString>& passStore() {
    static QHash<QString, QString> s;
    return s;
}

const char* noopPassphraseCallback(struct archive*, void*) {
    return nullptr;
}

QString escapeArchivePath(const QString& path) {
    QString out = QDir::cleanPath(path);
    out.replace(QLatin1Char('%'), QStringLiteral("%25"));
    out.replace(QLatin1Char('!'), QStringLiteral("%21"));
    return out;
}

QString unescapeArchivePath(QString path) {
    path.replace(QStringLiteral("%21"), QStringLiteral("!"));
    path.replace(QStringLiteral("%25"), QStringLiteral("%"));
    return QDir::cleanPath(path);
}

bool sanitizeInnerPath(const QString& raw, QString* outClean) {
    QString s = raw;
    s.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList parts = s.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList clean;
    clean.reserve(parts.size());
    for (const QString& p : parts) {
        if (p == QLatin1String("."))
            continue;
        if (p == QLatin1String(".."))
            return false;
        clean.append(p);
    }
    if (outClean)
        *outClean = clean.join(QLatin1Char('/'));
    return true;
}

bool looksLikePasswordError(const QString& err) {
    const QString low = err.toLower();
    return low.contains(QLatin1String("passphrase")) ||
           low.contains(QLatin1String("password")) ||
           low.contains(QLatin1String("encrypted")) ||
           low.contains(QLatin1String("incorrect")) ||
           low.contains(QLatin1String("wrong password")) ||
           low.contains(QLatin1String("wrong")) ||
           low.contains(QLatin1String("missing decryption"));
}

const QStringList& singleStreamExts() {
    static const QStringList kExts = {
        QStringLiteral(".zst"), QStringLiteral(".zstd"),
        QStringLiteral(".bz2"), QStringLiteral(".bz"),
        QStringLiteral(".gz"), QStringLiteral(".xz"),
        QStringLiteral(".lz4"), QStringLiteral(".lzma"),
        QStringLiteral(".lzo"), QStringLiteral(".z"),
    };
    return kExts;
}

const QStringList& multiTarExts() {
    static const QStringList kExts = {
        QStringLiteral(".tar.gz"), QStringLiteral(".tar.zst"), QStringLiteral(".tar.zstd"),
        QStringLiteral(".tar.xz"), QStringLiteral(".tar.bz2"), QStringLiteral(".tar.bz"),
        QStringLiteral(".tar.lz4"), QStringLiteral(".tar.lzma"), QStringLiteral(".tar.lzo"),
        QStringLiteral(".tar.lz"), QStringLiteral(".tar.z"),
    };
    return kExts;
}

bool isSingleStreamCompressedFile(const QString& path) {
    const QString low = QFileInfo(path).fileName().toLower();
    for (const QString& m : multiTarExts()) {
        if (low.endsWith(m))
            return false;
    }
    for (const QString& ext : singleStreamExts()) {
        if (low.endsWith(ext) && low.size() > ext.size())
            return true;
    }
    return false;
}

QString strippedSingleStreamName(const QString& fileName) {
    const QString low = fileName.toLower();
    for (const QString& ext : singleStreamExts()) {
        if (low.endsWith(ext) && fileName.size() > ext.size())
            return fileName.left(fileName.size() - ext.size());
    }
    return fileName + QStringLiteral(".out");
}

QStringList collectSplitZipVolumes(const QString& path) {
    const QFileInfo fi(path);
    const QString dirPath = fi.absolutePath();
    const QString fname = fi.fileName();
    const QString low = fname.toLower();

    static const QRegularExpression reZnn(QStringLiteral(R"(^(.*)\.z(\d{2,3})$)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression reZipNum(QStringLiteral(R"(^(.*\.zip)\.(\d{3,})$)"),
        QRegularExpression::CaseInsensitiveOption);

    if (const auto mNum = reZipNum.match(fname); mNum.hasMatch()) {
        const QString base = mNum.captured(1);
        const QRegularExpression siblingRe(
            QStringLiteral("^") + QRegularExpression::escape(base) + QStringLiteral(R"(\.(\d{3,})$)"),
            QRegularExpression::CaseInsensitiveOption);
        QList<std::pair<int, QString>> parts;
        for (const QFileInfo& entry : QDir(dirPath).entryInfoList(QDir::Files)) {
            if (const auto sm = siblingRe.match(entry.fileName()); sm.hasMatch())
                parts.append({ sm.captured(1).toInt(), entry.absoluteFilePath() });
        }
        std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        if (parts.size() > 1) {
            QStringList res;
            res.reserve(parts.size());
            for (const auto& p : parts)
                res.append(p.second);
            return res;
        }
        return {};
    }

    QString stem;
    if (const auto mz = reZnn.match(fname); mz.hasMatch()) {
        stem = mz.captured(1);
    } else if (low.endsWith(QLatin1String(".zip"))) {
        stem = fname.left(fname.size() - 4);
    } else {
        return {};
    }

    const QRegularExpression partRe(
        QStringLiteral("^") + QRegularExpression::escape(stem) + QStringLiteral(R"(\.z(\d{2,3})$)"),
        QRegularExpression::CaseInsensitiveOption);
    QList<std::pair<int, QString>> splitParts;
    QString finalZip;
    for (const QFileInfo& entry : QDir(dirPath).entryInfoList(QDir::Files)) {
        const QString ef = entry.fileName();
        if (const auto pm = partRe.match(ef); pm.hasMatch()) {
            splitParts.append({ pm.captured(1).toInt(), entry.absoluteFilePath() });
        } else if (ef.compare(stem + QStringLiteral(".zip"), Qt::CaseInsensitive) == 0) {
            finalZip = entry.absoluteFilePath();
        }
    }
    if (splitParts.isEmpty())
        return {};

    std::sort(splitParts.begin(), splitParts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    QStringList volumes;
    volumes.reserve(splitParts.size() + 1);
    for (const auto& p : splitParts)
        volumes.append(p.second);
    if (!finalZip.isEmpty())
        volumes.append(finalZip);
    return volumes;
}

QString preferred7zEntryFile(const QString& archivePath) {
    const QFileInfo fi(archivePath);
    const QString fname = fi.fileName();
    const QString dirPath = fi.absolutePath();

    const QStringList splitZip = collectSplitZipVolumes(archivePath);
    if (!splitZip.isEmpty())
        return splitZip.first();

    static const QRegularExpression reDotNum(QStringLiteral(R"(^(.*\.(?:7z|zip|rar))\.(\d{3,})$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = reDotNum.match(fname); m.hasMatch()) {
        const QString cand = dirPath + QLatin1Char('/') + m.captured(1) + QStringLiteral(".001");
        if (QFileInfo::exists(cand))
            return cand;
    }

    static const QRegularExpression rePartRar(QStringLiteral(R"(^(.*)\.part(\d+)\.rar$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = rePartRar.match(fname); m.hasMatch()) {
        const int width = static_cast<int>(m.captured(2).size());
        const QString one = dirPath + QLatin1Char('/') + m.captured(1) + QStringLiteral(".part")
            + QStringLiteral("1").rightJustified(width, QLatin1Char('0')) + QStringLiteral(".rar");
        if (QFileInfo::exists(one))
            return one;
    }

    return fi.absoluteFilePath();
}

#ifdef NEST_HAS_LIBARCHIVE
struct MultiVolumeReader {
    QStringList paths;
    int volIdx = 0;
    QFile file;
    std::array<char, 65536> buf{};
};

la_ssize_t mvReadCb(struct archive* a, void* clientData, const void** buff) {
    auto* mv = static_cast<MultiVolumeReader*>(clientData);
    while (mv->volIdx < mv->paths.size()) {
        if (!mv->file.isOpen()) {
            mv->file.setFileName(mv->paths.at(mv->volIdx));
            if (!mv->file.open(QIODevice::ReadOnly)) {
                archive_set_error(a, EIO, "Failed to open split volume");
                return -1;
            }
        }
        const qint64 n = mv->file.read(mv->buf.data(), static_cast<qint64>(mv->buf.size()));
        if (n > 0) {
            *buff = mv->buf.data();
            return static_cast<la_ssize_t>(n);
        }
        if (n < 0) {
            archive_set_error(a, EIO, "Failed reading split volume");
            return -1;
        }
        mv->file.close();
        ++mv->volIdx;
    }
    return 0;
}

la_int64_t mvSkipCb(struct archive*, void* clientData, la_int64_t request) {
    auto* mv = static_cast<MultiVolumeReader*>(clientData);
    la_int64_t remaining = request;
    while (remaining > 0 && mv->volIdx < mv->paths.size()) {
        if (!mv->file.isOpen()) {
            mv->file.setFileName(mv->paths.at(mv->volIdx));
            if (!mv->file.open(QIODevice::ReadOnly))
                return request - remaining;
        }
        const qint64 avail = mv->file.size() - mv->file.pos();
        if (remaining < avail) {
            mv->file.seek(mv->file.pos() + remaining);
            return request;
        }
        remaining -= avail;
        mv->file.close();
        ++mv->volIdx;
    }
    return request - remaining;
}

int mvCloseCb(struct archive*, void* clientData) {
    auto* mv = static_cast<MultiVolumeReader*>(clientData);
    if (mv && mv->file.isOpen())
        mv->file.close();
    return ARCHIVE_OK;
}

QString archiveErrStr(struct archive* a) {
    const char* s = a ? archive_error_string(a) : nullptr;
    return s ? QString::fromUtf8(s) : QString();
}

bool openLibArchiveReader(const QString& archivePath, const QString& password, bool rawMode,
    struct archive** outArchive, std::unique_ptr<MultiVolumeReader>* outMv, QString* outErr, bool* outEncrypted) {
    if (outArchive)
        *outArchive = nullptr;
    if (outMv)
        outMv->reset();
    if (outEncrypted)
        *outEncrypted = false;

    struct archive* a = archive_read_new();
    archive_read_support_filter_all(a);
    if (rawMode)
        archive_read_support_format_raw(a);
    else
        archive_read_support_format_all(a);

    const QByteArray passUtf8 = password.toUtf8();
    if (!passUtf8.isEmpty())
        archive_read_add_passphrase(a, passUtf8.constData());
    archive_read_set_passphrase_callback(a, nullptr, noopPassphraseCallback);

    const QStringList splitVols = collectSplitZipVolumes(archivePath);
    int r = ARCHIVE_FATAL;
    if (splitVols.size() > 1 && !rawMode) {
        auto mv = std::make_unique<MultiVolumeReader>();
        mv->paths = splitVols;
        r = archive_read_open2(a, mv.get(), nullptr, mvReadCb, mvSkipCb, mvCloseCb);
        if (r == ARCHIVE_OK)
            *outMv = std::move(mv);
    } else {
        const QByteArray pathNative = QFile::encodeName(QFileInfo(archivePath).absoluteFilePath());
        r = archive_read_open_filename(a, pathNative.constData(), 65536);
    }

    if (r != ARCHIVE_OK) {
        const QString err = archiveErrStr(a);
        if (outEncrypted)
            *outEncrypted = archive_read_has_encrypted_entries(a) > 0 || looksLikePasswordError(err);
        if (outErr)
            *outErr = err.isEmpty() ? QStringLiteral("Could not open archive") : err;
        archive_read_free(a);
        return false;
    }

    *outArchive = a;
    return true;
}
#endif

QString uniqueKeepBothExtractPath(const QString& targetPath) {
    const QFileInfo fi(targetPath);
    const QString dir = fi.absolutePath();
    const bool isDir = fi.isDir();
    const QString rawName = fi.fileName();
    QString stem = isDir ? rawName : fi.completeBaseName();
    QString ext = isDir ? QString() : fi.suffix();
    if (!isDir && rawName.startsWith(QLatin1Char('.')) && rawName.indexOf(QLatin1Char('.'), 1) < 0) {
        stem = rawName;
        ext.clear();
    }
    for (int i = 1; i < 10000; ++i) {
        const QString tag = QStringLiteral(" (%1)").arg(i);
        const QString name = ext.isEmpty() ? (stem + tag) : (stem + tag + QLatin1Char('.') + ext);
        const QString cand = dir + QLatin1Char('/') + name;
        if (!QFileInfo::exists(cand) && !QFileInfo(cand).isSymLink())
            return cand;
    }
    return targetPath + QStringLiteral(" (1)");
}

// Computes relative extraction path inside destDir given an entry normalized path and either a subPath prefix or explicit selection list.
bool matchAndMapExtractRel(const QString& norm, const QString& prefix, const QStringList& selectedTargets, QString* outRel) {
    if (!selectedTargets.isEmpty()) {
        for (const QString& tgt : selectedTargets) {
            if (tgt.isEmpty())
                continue;
            if (norm == tgt || norm.startsWith(tgt + QLatin1Char('/'))) {
                const int slash = tgt.lastIndexOf(QLatin1Char('/'));
                const QString basePrefix = (slash >= 0) ? tgt.left(slash + 1) : QString();
                const QString rel = basePrefix.isEmpty() ? norm : norm.mid(basePrefix.size());
                if (rel.isEmpty())
                    return false;
                if (outRel)
                    *outRel = rel;
                return true;
            }
        }
        return false;
    }
    if (!prefix.isEmpty() && !norm.startsWith(prefix))
        return false;
    const QString rel = prefix.isEmpty() ? norm : norm.mid(prefix.size());
    if (rel.isEmpty())
        return false;
    if (outRel)
        *outRel = rel;
    return true;
}

bool is7zOrRarFile(const QString& path) {
    const QString low = QFileInfo(path).fileName().toLower();
    if (low.endsWith(QLatin1String(".7z")) || low.endsWith(QLatin1String(".rar")))
        return true;
    static const QRegularExpression reMulti(QStringLiteral(R"(\.(?:7z\.\d{3,}|r\d{2,3}|part\d+\.rar)$)"));
    return reMulti.match(low).hasMatch();
}

bool isRarFile(const QString& path) {
    const QString low = QFileInfo(path).fileName().toLower();
    if (low.endsWith(QLatin1String(".rar")))
        return true;
    static const QRegularExpression reMulti(QStringLiteral(R"(\.(?:r\d{2,3}|part\d+\.rar)$)"));
    return reMulti.match(low).hasMatch();
}

QProcessEnvironment cLocaleEnv() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    return env;
}

bool listDirectoryWith7z(const QString& archivePath, const QString& cleanDir, const QString& password,
    QList<ArchiveItemEntry>* outEntries, bool* outNeedsPassword, QString* outError, const std::atomic_bool* cancelFlag) {
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    const QString sz = QStandardPaths::findExecutable(QStringLiteral("7z"));
    if (sz.isEmpty())
        return false;

    const QString targetFile = preferred7zEntryFile(archivePath);
    QProcess proc;
    proc.setProcessEnvironment(cLocaleEnv());
    QStringList args{ QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-ba"),
        password.isEmpty() ? QStringLiteral("-p") : (QStringLiteral("-p") + password),
        QStringLiteral("--"), targetFile };
    proc.start(sz, args);
    proc.closeWriteChannel();
    while (!proc.waitForFinished(60)) {
        if (cancelFlag && cancelFlag->load()) {
            proc.kill();
            proc.waitForFinished(300);
            return false;
        }
    }

    const QString outStr = QString::fromUtf8(proc.readAllStandardOutput());
    const QString errStr = QString::fromUtf8(proc.readAllStandardError());
    const QString combinedErr = errStr + QLatin1Char('\n') + outStr;
    if (proc.exitCode() != 0) {
        if (looksLikePasswordError(combinedErr)) {
            if (outNeedsPassword)
                *outNeedsPassword = true;
            if (outError)
                *outError = I18n::instance()->tr(password.isEmpty() ? QStringLiteral("archive_pass_title") : QStringLiteral("archive_wrong_pass"));
        } else if (outError && outError->isEmpty()) {
            *outError = errStr.trimmed();
        }
        return false;
    }

    const QString prefix = cleanDir.isEmpty() ? QString() : (cleanDir + QLatin1Char('/'));
    QHash<QString, ArchiveItemEntry> dedup;
    const QStringList blocks = outStr.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts);
    const QString absClean = QFileInfo(archivePath).absoluteFilePath();

    for (const QString& block : blocks) {
        if (cancelFlag && cancelFlag->load())
            return false;
        QString rawPath;
        bool isDirAttr = false;
        bool isEnc = false;
        qint64 szVal = 0;
        QDateTime mtime;

        for (const QString& line : block.split(QLatin1Char('\n'))) {
            const int eq = line.indexOf(QStringLiteral(" = "));
            if (eq < 0)
                continue;
            const QString k = line.left(eq).trimmed();
            const QString v = line.mid(eq + 3).trimmed();
            if (k == QLatin1String("Path"))
                rawPath = v;
            else if (k == QLatin1String("Size"))
                szVal = std::max<qint64>(0, v.toLongLong());
            else if (k == QLatin1String("Folder"))
                isDirAttr = (v == QLatin1String("+"));
            else if (k == QLatin1String("Encrypted"))
                isEnc = (v == QLatin1String("+"));
            else if (k == QLatin1String("Modified"))
                mtime = QDateTime::fromString(v.left(19), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        }

        QString norm;
        if (!sanitizeInnerPath(rawPath, &norm) || norm.isEmpty())
            continue;
        if (!prefix.isEmpty() && !norm.startsWith(prefix))
            continue;
        const QString rel = prefix.isEmpty() ? norm : norm.mid(prefix.size());
        if (rel.isEmpty())
            continue;

        const int slash = rel.indexOf(QLatin1Char('/'));
        const bool synthDir = (slash >= 0);
        const QString childName = synthDir ? rel.left(slash) : rel;
        const QString childInner = prefix + childName;
        const bool entryIsDir = synthDir || isDirAttr;

        auto it = dedup.find(childName);
        if (it == dedup.end()) {
            ArchiveItemEntry item;
            item.name = childName;
            item.innerPath = childInner;
            item.uri = ArchiveHelper::makeArchiveUri(absClean, childInner);
            item.isDir = entryIsDir;
            item.isEncrypted = isEnc;
            item.size = entryIsDir ? 0 : szVal;
            item.modified = mtime;
            dedup.insert(childName, item);
        } else {
            if (entryIsDir && !synthDir) {
                it->isDir = true;
                it->size = 0;
            }
            if (isEnc)
                it->isEncrypted = true;
        }
    }

    if (outEntries)
        *outEntries = dedup.values();
    return true;
}

bool listDirectoryWithUnrar(const QString& archivePath, const QString& cleanDir, const QString& password,
    QList<ArchiveItemEntry>* outEntries, bool* outNeedsPassword, QString* outError, const std::atomic_bool* cancelFlag) {
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    const QString unrar = QStandardPaths::findExecutable(QStringLiteral("unrar"));
    if (unrar.isEmpty())
        return false;

    const QString targetFile = preferred7zEntryFile(archivePath);
    QProcess proc;
    proc.setProcessEnvironment(cLocaleEnv());
    const QStringList args{ QStringLiteral("lt"),
        password.isEmpty() ? QStringLiteral("-p-") : (QStringLiteral("-p") + password),
        QStringLiteral("--"), targetFile };
    proc.start(unrar, args);
    proc.closeWriteChannel();
    while (!proc.waitForFinished(60)) {
        if (cancelFlag && cancelFlag->load()) {
            proc.kill();
            proc.waitForFinished(300);
            return false;
        }
    }

    const QString outStr = QString::fromUtf8(proc.readAllStandardOutput());
    const QString errStr = QString::fromUtf8(proc.readAllStandardError());
    const QString combined = errStr + QLatin1Char('\n') + outStr;
    if (proc.exitCode() != 0) {
        if (looksLikePasswordError(combined)) {
            if (outNeedsPassword)
                *outNeedsPassword = true;
            if (outError)
                *outError = I18n::instance()->tr(password.isEmpty() ? QStringLiteral("archive_pass_title") : QStringLiteral("archive_wrong_pass"));
        } else if (outError) {
            *outError = errStr.trimmed().isEmpty() ? outStr.trimmed() : errStr.trimmed();
        }
        return false;
    }

    const QString prefix = cleanDir.isEmpty() ? QString() : (cleanDir + QLatin1Char('/'));
    QHash<QString, ArchiveItemEntry> dedup;
    const QString absClean = QFileInfo(archivePath).absoluteFilePath();
    const QStringList blocks = outStr.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts);

    for (const QString& block : blocks) {
        if (cancelFlag && cancelFlag->load())
            return false;
        QString rawPath;
        bool isDirAttr = false;
        bool isSymlinkAttr = false;
        bool isEnc = false;
        qint64 szVal = 0;
        QDateTime mtime;

        for (const QString& line : block.split(QLatin1Char('\n'))) {
            const int colon = line.indexOf(QLatin1Char(':'));
            if (colon < 0)
                continue;
            const QString k = line.left(colon).trimmed();
            const QString v = line.mid(colon + 1).trimmed();
            if (k == QLatin1String("Name"))
                rawPath = v;
            else if (k == QLatin1String("Type")) {
                isDirAttr = v.compare(QLatin1String("Directory"), Qt::CaseInsensitive) == 0;
                isSymlinkAttr = v.contains(QLatin1String("Symbolic"), Qt::CaseInsensitive);
            } else if (k == QLatin1String("Size"))
                szVal = std::max<qint64>(0, v.toLongLong());
            else if (k == QLatin1String("Flags") && v.contains(QLatin1String("Encrypted"), Qt::CaseInsensitive))
                isEnc = true;
            else if (k == QLatin1String("mtime") || k == QLatin1String("Modified"))
                mtime = QDateTime::fromString(v.left(19), QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        }
        if (rawPath.isEmpty())
            continue;

        QString norm;
        if (!sanitizeInnerPath(rawPath, &norm) || norm.isEmpty())
            continue;
        if (!prefix.isEmpty() && !norm.startsWith(prefix))
            continue;
        const QString rel = prefix.isEmpty() ? norm : norm.mid(prefix.size());
        if (rel.isEmpty())
            continue;

        const int slash = rel.indexOf(QLatin1Char('/'));
        const bool synthDir = (slash >= 0);
        const QString childName = synthDir ? rel.left(slash) : rel;
        const QString childInner = prefix + childName;
        const bool entryIsDir = synthDir || isDirAttr;

        auto it = dedup.find(childName);
        if (it == dedup.end()) {
            ArchiveItemEntry item;
            item.name = childName;
            item.innerPath = childInner;
            item.uri = ArchiveHelper::makeArchiveUri(absClean, childInner);
            item.isDir = entryIsDir;
            item.isSymlink = !synthDir && isSymlinkAttr;
            item.isEncrypted = isEnc;
            item.size = entryIsDir ? 0 : szVal;
            item.modified = mtime;
            dedup.insert(childName, item);
        } else {
            if (entryIsDir && !synthDir) {
                it->isDir = true;
                it->size = 0;
            }
            if (isEnc)
                it->isEncrypted = true;
        }
    }

    if (outEntries)
        *outEntries = dedup.values();
    return true;
}

bool extractWith7z(const QString& archivePath, const QString& destDir, const QString& password,
    const QString& prefix, const QStringList& selectedTargets, const std::atomic_bool& cancelFlag,
    const ArchiveHelper::ProgressCb& onProgress, const ArchiveHelper::ConflictCb& onConflict,
    bool* outNeedsPassword, QString* outError) {
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    const QString sz = QStandardPaths::findExecutable(QStringLiteral("7z"));
    if (sz.isEmpty())
        return false;

    QTemporaryDir stageDir;
    if (!stageDir.isValid()) {
        if (outError)
            *outError = QStringLiteral("Failed to create temp extract directory");
        return false;
    }

    const QString targetFile = preferred7zEntryFile(archivePath);
    QProcess proc;
    proc.setProcessEnvironment(cLocaleEnv());
    QStringList args{ QStringLiteral("x"), QStringLiteral("-y"),
        password.isEmpty() ? QStringLiteral("-p") : (QStringLiteral("-p") + password),
        QStringLiteral("-o") + stageDir.path(),
        QStringLiteral("--"), targetFile };
    proc.start(sz, args);
    proc.closeWriteChannel();
    while (!proc.waitForFinished(75)) {
        if (cancelFlag.load()) {
            proc.kill();
            proc.waitForFinished(300);
            return false;
        }
        if (onProgress)
            onProgress(QFileInfo(archivePath).fileName(), 0.25, 0, 0);
    }

    const QString errOut = QString::fromUtf8(proc.readAllStandardError()) + QLatin1Char('\n') + QString::fromUtf8(proc.readAllStandardOutput());
    if (proc.exitCode() != 0) {
        if (looksLikePasswordError(errOut)) {
            if (outNeedsPassword)
                *outNeedsPassword = true;
            if (outError)
                *outError = I18n::instance()->tr(password.isEmpty() ? QStringLiteral("archive_pass_title") : QStringLiteral("archive_wrong_pass"));
        } else if (outError && outError->isEmpty()) {
            *outError = errOut.trimmed();
        }
        return false;
    }

    QDir().mkpath(destDir);
    const QString cleanDestRoot = QDir::cleanPath(QFileInfo(destDir).absoluteFilePath());
    const QString stageRoot = QDir::cleanPath(stageDir.path());

    QDirIterator it(stageRoot, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    QStringList stagedPaths;
    while (it.hasNext()) {
        if (cancelFlag.load())
            return false;
        stagedPaths.append(it.next());
    }

    int idx = 0;
    const int total = static_cast<int>(stagedPaths.size());
    for (const QString& srcPath : stagedPaths) {
        if (cancelFlag.load())
            return false;
        const QString relFromStage = QDir(stageRoot).relativeFilePath(srcPath);
        QString norm;
        if (!sanitizeInnerPath(relFromStage, &norm) || norm.isEmpty())
            continue;
        QString rel;
        if (!matchAndMapExtractRel(norm, prefix, selectedTargets, &rel))
            continue;

        QString targetPath = QDir::cleanPath(cleanDestRoot + QLatin1Char('/') + rel);
        if (targetPath != cleanDestRoot && !targetPath.startsWith(cleanDestRoot + QLatin1Char('/')))
            continue;

        const QFileInfo sfi(srcPath);
        if (sfi.isDir()) {
            QDir().mkpath(targetPath);
            ++idx;
            continue;
        }

        if (QFileInfo::exists(targetPath) || QFileInfo(targetPath).isSymLink()) {
            QString action = QStringLiteral("overwrite");
            if (onConflict)
                action = onConflict(norm, targetPath, false);
            if (action == QLatin1String("cancel"))
                return false;
            if (action == QLatin1String("skip")) {
                ++idx;
                continue;
            }
            if (action == QLatin1String("keepBoth") || action == QLatin1String("keep_both"))
                targetPath = uniqueKeepBothExtractPath(targetPath);
            else
                QFile::remove(targetPath);
        }

        QDir().mkpath(QFileInfo(targetPath).absolutePath());
        if (sfi.isSymLink()) {
            const QString tgt = sfi.symLinkTarget();
            if (!tgt.isEmpty() && !QFileInfo(tgt).isAbsolute()) {
                const QString resolved = QDir::cleanPath(QFileInfo(targetPath).absolutePath() + QLatin1Char('/') + tgt);
                if (resolved.startsWith(cleanDestRoot + QLatin1Char('/')))
                    QFile::link(tgt, targetPath);
            }
        } else {
            if (!QFile::rename(srcPath, targetPath)) {
                if (!QFile::copy(srcPath, targetPath)) {
                    if (outError)
                        *outError = QStringLiteral("Failed to write %1").arg(targetPath);
                    return false;
                }
            }
        }

        ++idx;
        if (onProgress && total > 0)
            onProgress(rel, std::clamp(static_cast<qreal>(idx) / static_cast<qreal>(total), 0.0, 1.0), idx, total);
    }
    return true;
}

bool extractWithUnrar(const QString& archivePath, const QString& destDir, const QString& password,
    const QString& prefix, const QStringList& selectedTargets, const std::atomic_bool& cancelFlag,
    const ArchiveHelper::ProgressCb& onProgress, const ArchiveHelper::ConflictCb& onConflict,
    bool* outNeedsPassword, QString* outError) {
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    const QString unrar = QStandardPaths::findExecutable(QStringLiteral("unrar"));
    if (unrar.isEmpty())
        return false;

    QTemporaryDir stageDir;
    if (!stageDir.isValid()) {
        if (outError)
            *outError = QStringLiteral("Failed to create temp extract directory");
        return false;
    }

    const QString targetFile = preferred7zEntryFile(archivePath);
    QProcess proc;
    proc.setProcessEnvironment(cLocaleEnv());
    QString stageDest = stageDir.path();
    if (!stageDest.endsWith(QLatin1Char('/')))
        stageDest.append(QLatin1Char('/'));
    const QStringList args{ QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o+"),
        password.isEmpty() ? QStringLiteral("-p-") : (QStringLiteral("-p") + password),
        QStringLiteral("--"), targetFile, stageDest };
    proc.start(unrar, args);
    proc.closeWriteChannel();
    while (!proc.waitForFinished(75)) {
        if (cancelFlag.load()) {
            proc.kill();
            proc.waitForFinished(300);
            return false;
        }
        if (onProgress)
            onProgress(QFileInfo(archivePath).fileName(), 0.25, 0, 0);
    }

    const QString errOut = QString::fromUtf8(proc.readAllStandardError()) + QLatin1Char('\n') + QString::fromUtf8(proc.readAllStandardOutput());
    if (proc.exitCode() != 0) {
        if (looksLikePasswordError(errOut)) {
            if (outNeedsPassword)
                *outNeedsPassword = true;
            if (outError)
                *outError = I18n::instance()->tr(password.isEmpty() ? QStringLiteral("archive_pass_title") : QStringLiteral("archive_wrong_pass"));
        } else if (outError && outError->isEmpty()) {
            *outError = errOut.trimmed();
        }
        return false;
    }

    QDir().mkpath(destDir);
    const QString cleanDestRoot = QDir::cleanPath(QFileInfo(destDir).absoluteFilePath());
    const QString stageRoot = QDir::cleanPath(stageDir.path());

    QDirIterator it(stageRoot, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    QStringList stagedPaths;
    while (it.hasNext()) {
        if (cancelFlag.load())
            return false;
        stagedPaths.append(it.next());
    }

    int idx = 0;
    const int total = static_cast<int>(stagedPaths.size());
    for (const QString& srcPath : stagedPaths) {
        if (cancelFlag.load())
            return false;
        const QString relFromStage = QDir(stageRoot).relativeFilePath(srcPath);
        QString norm;
        if (!sanitizeInnerPath(relFromStage, &norm) || norm.isEmpty())
            continue;
        QString rel;
        if (!matchAndMapExtractRel(norm, prefix, selectedTargets, &rel))
            continue;

        QString targetPath = QDir::cleanPath(cleanDestRoot + QLatin1Char('/') + rel);
        if (targetPath != cleanDestRoot && !targetPath.startsWith(cleanDestRoot + QLatin1Char('/')))
            continue;

        const QFileInfo sfi(srcPath);
        if (sfi.isDir()) {
            QDir().mkpath(targetPath);
            ++idx;
            continue;
        }
        if (QFileInfo::exists(targetPath) || QFileInfo(targetPath).isSymLink()) {
            QString action = QStringLiteral("overwrite");
            if (onConflict)
                action = onConflict(norm, targetPath, false);
            if (action == QLatin1String("cancel"))
                return false;
            if (action == QLatin1String("skip")) {
                ++idx;
                continue;
            }
            if (action == QLatin1String("keepBoth") || action == QLatin1String("keep_both"))
                targetPath = uniqueKeepBothExtractPath(targetPath);
            else
                QFile::remove(targetPath);
        }
        QDir().mkpath(QFileInfo(targetPath).absolutePath());
        if (!QFile::rename(srcPath, targetPath)) {
            if (!QFile::copy(srcPath, targetPath)) {
                if (outError)
                    *outError = QStringLiteral("Failed to write %1").arg(targetPath);
                return false;
            }
        }
        ++idx;
        if (onProgress && total > 0)
            onProgress(rel, std::clamp(static_cast<qreal>(idx) / static_cast<qreal>(total), 0.0, 1.0), idx, total);
    }
    return true;
}

struct CompressItem {
    QString fsPath;
    QString relPath;
    bool isDir = false;
    bool isSymlink = false;
    QString linkTarget;
    qint64 size = 0;
    QDateTime mtime;
    uint mode = 0;
};

void collectCompressItems(const QString& fsPath, const QString& relPath, QList<CompressItem>& out,
    qint64& totalBytes, const std::atomic_bool& cancelFlag) {
    if (cancelFlag.load())
        return;

    const QFileInfo fi(fsPath);
    CompressItem item;
    item.fsPath = fsPath;
    item.relPath = relPath;
    item.isSymlink = fi.isSymLink();
    item.isDir = !item.isSymlink && fi.isDir();
    item.linkTarget = item.isSymlink ? fi.symLinkTarget() : QString();
    item.size = (item.isDir || item.isSymlink) ? 0 : std::max<qint64>(0, fi.size());
    item.mtime = fi.lastModified();
    if (item.isDir)
        item.mode = 0755;
    else if (item.isSymlink)
        item.mode = 0777;
    else
        item.mode = fi.isExecutable() ? 0755u : 0644u;

    out.append(item);
    totalBytes += item.size;

    if (item.isDir) {
        QDir d(fsPath);
        const QFileInfoList children =
            d.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const QFileInfo& child : children) {
            if (cancelFlag.load())
                return;
            collectCompressItems(child.filePath(), relPath + QLatin1Char('/') + child.fileName(), out, totalBytes,
                cancelFlag);
        }
    }
}

bool extractMatchedInternal(const QString& archivePath, const QString& destDir, const QString& password,
    const QString& innerSubPath, const QStringList& innerTargets, const std::atomic_bool& cancelFlag,
    const ArchiveHelper::ProgressCb& onProgress, const ArchiveHelper::ConflictCb& onConflict,
    bool* outNeedsPassword, QString* outError) {
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    QString cleanSub;
    if (!sanitizeInnerPath(innerSubPath, &cleanSub)) {
        if (outError)
            *outError = QStringLiteral("Invalid sub-path");
        return false;
    }
    const QString prefix = cleanSub.isEmpty() ? QString() : (cleanSub + QLatin1Char('/'));

    QStringList sanitizedTargets;
    sanitizedTargets.reserve(innerTargets.size());
    for (const QString& t : innerTargets) {
        QString ct;
        if (!sanitizeInnerPath(t, &ct) || ct.isEmpty()) {
            if (outError)
                *outError = QStringLiteral("Invalid entry path");
            return false;
        }
        sanitizedTargets.append(ct);
    }

#ifdef NEST_HAS_LIBARCHIVE
    const bool allowRaw = isSingleStreamCompressedFile(archivePath);
    auto runLibarchive = [&](bool rawMode, bool* outSawAny) -> bool {
        if (outSawAny)
            *outSawAny = false;

        qint64 totalBytes = 0;
        int totalCount = 0;
        {
            struct archive* pA = nullptr;
            std::unique_ptr<MultiVolumeReader> mv;
            bool enc = false;
            QString openErr;
            if (openLibArchiveReader(archivePath, password, rawMode, &pA, &mv, &openErr, &enc)) {
                struct archive_entry* entry = nullptr;
                while (archive_read_next_header(pA, &entry) == ARCHIVE_OK) {
                    const QString rawPath = rawMode
                        ? strippedSingleStreamName(QFileInfo(archivePath).fileName())
                        : QString::fromUtf8(archive_entry_pathname_utf8(entry));
                    QString norm;
                    if (!sanitizeInnerPath(rawPath, &norm) || norm.isEmpty())
                        continue;
                    if (!matchAndMapExtractRel(norm, prefix, sanitizedTargets, nullptr))
                        continue;
                    ++totalCount;
                    if (archive_entry_filetype(entry) != AE_IFDIR)
                        totalBytes += std::max<qint64>(0, static_cast<qint64>(archive_entry_size(entry)));
                    archive_read_data_skip(pA);
                }
                archive_read_free(pA);
            }
        }

        struct archive* a = nullptr;
        std::unique_ptr<MultiVolumeReader> mv;
        bool openEnc = false;
        QString openErr;
        if (!openLibArchiveReader(archivePath, password, rawMode, &a, &mv, &openErr, &openEnc)) {
            if (openEnc && outNeedsPassword)
                *outNeedsPassword = true;
            if (outError && outError->isEmpty())
                *outError = openErr;
            return false;
        }

        const bool destExistedBefore = QFileInfo::exists(destDir);
        bool anyFileWritten = false;
        QStringList pendingDirs;
        const QString cleanDestRoot = QDir::cleanPath(QFileInfo(destDir).absoluteFilePath());

        struct archive_entry* entry = nullptr;
        int r = ARCHIVE_OK;
        qint64 bytesDone = 0;
        int idx = 0;
        std::array<char, 65536> buf{};
        bool ok = true;

        while ((r = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
            if (outSawAny)
                *outSawAny = true;
            if (cancelFlag.load()) {
                ok = false;
                break;
            }

            const QString rawPath = rawMode
                ? strippedSingleStreamName(QFileInfo(archivePath).fileName())
                : QString::fromUtf8(archive_entry_pathname_utf8(entry));
            QString norm;
            if (!sanitizeInnerPath(rawPath, &norm) || norm.isEmpty()) {
                archive_read_data_skip(a);
                continue;
            }
            QString rel;
            if (!matchAndMapExtractRel(norm, prefix, sanitizedTargets, &rel)) {
                archive_read_data_skip(a);
                continue;
            }

            const QString rawTarget = cleanDestRoot + QLatin1Char('/') + rel;
            QString targetPath = QDir::cleanPath(rawTarget);
            if (targetPath != cleanDestRoot && !targetPath.startsWith(cleanDestRoot + QLatin1Char('/'))) {
                archive_read_data_skip(a);
                continue;
            }

            const mode_t ftype = rawMode ? AE_IFREG : archive_entry_filetype(entry);
            const bool isDir = (ftype == AE_IFDIR);
            const bool isSymlink = (ftype == AE_IFLNK);

            if (isDir) {
                pendingDirs.append(targetPath);
                archive_read_data_skip(a);
                ++idx;
                continue;
            }

            if (QFileInfo::exists(targetPath) || QFileInfo(targetPath).isSymLink()) {
                QString action = QStringLiteral("overwrite");
                if (onConflict)
                    action = onConflict(norm, targetPath, false);
                if (action == QLatin1String("cancel")) {
                    ok = false;
                    break;
                }
                if (action == QLatin1String("skip")) {
                    bytesDone += std::max<qint64>(0, static_cast<qint64>(archive_entry_size(entry)));
                    archive_read_data_skip(a);
                    ++idx;
                    continue;
                }
                if (action == QLatin1String("keepBoth") || action == QLatin1String("keep_both"))
                    targetPath = uniqueKeepBothExtractPath(targetPath);
                else
                    QFile::remove(targetPath);
            }

            if (isSymlink) {
                QDir().mkpath(QFileInfo(targetPath).absolutePath());
                const QString tgt = QString::fromUtf8(archive_entry_symlink_utf8(entry));
                if (!tgt.isEmpty() && !QFileInfo(tgt).isAbsolute()) {
                    const QString resolved = QDir::cleanPath(QFileInfo(targetPath).absolutePath() + QLatin1Char('/') + tgt);
                    if (resolved.startsWith(cleanDestRoot + QLatin1Char('/')) && QFile::link(tgt, targetPath))
                        anyFileWritten = true;
                }
                archive_read_data_skip(a);
                ++idx;
                continue;
            }

            la_ssize_t firstRead = archive_read_data(a, buf.data(), buf.size());
            if (firstRead < 0) {
                const QString err = archiveErrStr(a);
                if (archive_entry_is_encrypted(entry) > 0 || looksLikePasswordError(err)) {
                    if (outNeedsPassword)
                        *outNeedsPassword = true;
                }
                if (outError)
                    *outError = err;
                ok = false;
                break;
            }

            QDir().mkpath(QFileInfo(targetPath).absolutePath());
            QFile out(targetPath);
            if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                if (outError)
                    *outError = out.errorString();
                ok = false;
                break;
            }

            la_ssize_t n = firstRead;
            if (firstRead > 0) {
                if (out.write(buf.data(), firstRead) != firstRead) {
                    if (outError)
                        *outError = out.errorString();
                    ok = false;
                } else {
                    bytesDone += firstRead;
                    if (onProgress && totalBytes > 0) {
                        onProgress(rel, std::clamp(static_cast<qreal>(bytesDone) / static_cast<qreal>(totalBytes), 0.0, 1.0),
                            bytesDone, totalBytes);
                    }
                }
            }

            while (ok && (n = archive_read_data(a, buf.data(), buf.size())) > 0) {
                if (cancelFlag.load()) {
                    ok = false;
                    break;
                }
                if (out.write(buf.data(), n) != n) {
                    if (outError)
                        *outError = out.errorString();
                    ok = false;
                    break;
                }
                bytesDone += n;
                if (onProgress && totalBytes > 0) {
                    onProgress(rel, std::clamp(static_cast<qreal>(bytesDone) / static_cast<qreal>(totalBytes), 0.0, 1.0),
                        bytesDone, totalBytes);
                }
            }
            out.close();

            if (!ok || n < 0) {
                QFile::remove(targetPath);
                if (n < 0) {
                    const QString err = archiveErrStr(a);
                    if (archive_entry_is_encrypted(entry) > 0 || looksLikePasswordError(err)) {
                        if (outNeedsPassword)
                            *outNeedsPassword = true;
                    }
                    if (outError)
                        *outError = err;
                }
                ok = false;
                break;
            }
            anyFileWritten = true;

            const mode_t perm = rawMode ? 0644u : archive_entry_perm(entry);
            if (perm != 0) {
                QFileDevice::Permissions qp;
                if (perm & 0400) qp |= QFileDevice::ReadOwner;
                if (perm & 0200) qp |= QFileDevice::WriteOwner;
                if (perm & 0100) qp |= QFileDevice::ExeOwner;
                if (perm & 0040) qp |= QFileDevice::ReadGroup;
                if (perm & 0020) qp |= QFileDevice::WriteGroup;
                if (perm & 0010) qp |= QFileDevice::ExeGroup;
                if (perm & 0004) qp |= QFileDevice::ReadOther;
                if (perm & 0002) qp |= QFileDevice::WriteOther;
                if (perm & 0001) qp |= QFileDevice::ExeOther;
                if (qp)
                    QFile::setPermissions(targetPath, qp);
            }

            ++idx;
            if (onProgress && totalBytes == 0 && totalCount > 0) {
                onProgress(rel, static_cast<qreal>(idx) / static_cast<qreal>(totalCount), idx, totalCount);
            }
        }

        if (ok && r != ARCHIVE_EOF) {
            const QString err = archiveErrStr(a);
            if (archive_read_has_encrypted_entries(a) > 0 || looksLikePasswordError(err)) {
                if (outNeedsPassword)
                    *outNeedsPassword = true;
            }
            if (outError && outError->isEmpty())
                *outError = err;
            ok = false;
        }

        if (ok) {
            QDir().mkpath(destDir);
            for (const QString& d : pendingDirs)
                QDir().mkpath(d);
        } else if (!destExistedBefore && !anyFileWritten && QFileInfo::exists(destDir)) {
            QDir(destDir).removeRecursively();
        }

        archive_read_free(a);
        return ok;
    };

    bool sawAny = false;
    if (runLibarchive(false, &sawAny))
        return true;

    if (allowRaw && !sawAny && (!outNeedsPassword || !*outNeedsPassword)) {
        if (outError)
            outError->clear();
        if (runLibarchive(true, &sawAny))
            return true;
    }

    if (cancelFlag.load())
        return false;

    if (extractWith7z(archivePath, destDir, password, prefix, sanitizedTargets, cancelFlag, onProgress, onConflict,
            outNeedsPassword, outError)) {
        return true;
    }
    if (isRarFile(archivePath) && !cancelFlag.load() && (!outNeedsPassword || !*outNeedsPassword)) {
        return extractWithUnrar(archivePath, destDir, password, prefix, sanitizedTargets, cancelFlag, onProgress, onConflict,
            outNeedsPassword, outError);
    }
    return false;
#else
    if (extractWith7z(archivePath, destDir, password, prefix, sanitizedTargets, cancelFlag, onProgress, onConflict,
            outNeedsPassword, outError)) {
        return true;
    }
    if (isRarFile(archivePath) && !cancelFlag.load() && (!outNeedsPassword || !*outNeedsPassword)) {
        return extractWithUnrar(archivePath, destDir, password, prefix, sanitizedTargets, cancelFlag, onProgress, onConflict,
            outNeedsPassword, outError);
    }
    return false;
#endif
}

} // namespace

bool ArchiveHelper::isArchiveFile(const QString& localPath) {
    const QFileInfo fi(localPath);
    if (fi.isDir())
        return false;
    const QString low = fi.fileName().toLower();
    for (const QString& ext : multiTarExts()) {
        if (low.endsWith(ext))
            return true;
    }
    static const QRegularExpression reSplit(
        QStringLiteral(R"(\.(z\d{2,3}|r\d{2,3}|part\d+\.rar|(?:zip|7z|rar)\.\d{3,})$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (reSplit.match(low).hasMatch())
        return true;

    static const QSet<QString> kSingleExts = {
        QStringLiteral("zip"), QStringLiteral("cbz"), QStringLiteral("jar"), QStringLiteral("apk"),
        QStringLiteral("xpi"), QStringLiteral("epub"),
        QStringLiteral("7z"), QStringLiteral("cb7"), QStringLiteral("rar"), QStringLiteral("cbr"),
        QStringLiteral("tar"), QStringLiteral("tgz"), QStringLiteral("tzst"), QStringLiteral("txz"),
        QStringLiteral("tbz"), QStringLiteral("tbz2"), QStringLiteral("tlz"), QStringLiteral("iso"),
        QStringLiteral("cpio"), QStringLiteral("cab"), QStringLiteral("deb"), QStringLiteral("rpm"),
        QStringLiteral("ar"), QStringLiteral("xar"), QStringLiteral("lha"), QStringLiteral("lzh"),
        QStringLiteral("wim"),
        QStringLiteral("zst"), QStringLiteral("zstd"), QStringLiteral("bz2"), QStringLiteral("bz"),
        QStringLiteral("gz"), QStringLiteral("xz"), QStringLiteral("lz4"), QStringLiteral("lzma"),
        QStringLiteral("lzo"), QStringLiteral("z"),
    };
    return kSingleExts.contains(fi.suffix().toLower());
}

bool ArchiveHelper::isArchiveUri(const QString& uri) {
    return uri.startsWith(QLatin1String("archive://"));
}

ArchiveUriParts ArchiveHelper::parseArchiveUri(const QString& uri) {
    ArchiveUriParts res;
    if (!isArchiveUri(uri))
        return res;
    QString rest = uri.mid(10);
    const int bang = rest.indexOf(QLatin1Char('!'));
    if (bang < 0) {
        res.archivePath = unescapeArchivePath(rest);
        res.innerPath = QString();
    } else {
        res.archivePath = unescapeArchivePath(rest.left(bang));
        QString inner;
        if (!sanitizeInnerPath(rest.mid(bang + 1), &inner))
            return ArchiveUriParts{};
        res.innerPath = inner;
    }
    res.valid = !res.archivePath.isEmpty();
    return res;
}

QString ArchiveHelper::makeArchiveUri(const QString& archivePath, const QString& innerPath) {
    QString cleanInner;
    if (!sanitizeInnerPath(innerPath, &cleanInner))
        cleanInner.clear();
    const QString base = QStringLiteral("archive://") + escapeArchivePath(archivePath) + QLatin1Char('!');
    return cleanInner.isEmpty() ? base : (base + QLatin1Char('/') + cleanInner);
}

QString ArchiveHelper::parentUriOfArchive(const QString& uri) {
    const ArchiveUriParts parts = parseArchiveUri(uri);
    if (!parts.valid)
        return {};
    if (parts.innerPath.isEmpty())
        return QFileInfo(parts.archivePath).absolutePath();
    const int slash = parts.innerPath.lastIndexOf(QLatin1Char('/'));
    if (slash < 0)
        return makeArchiveUri(parts.archivePath, QString());
    return makeArchiveUri(parts.archivePath, parts.innerPath.left(slash));
}

QString ArchiveHelper::archiveStemName(const QString& archivePath) {
    const QString name = QFileInfo(archivePath).fileName();
    const QString low = name.toLower();
    for (const QString& ext : multiTarExts()) {
        if (low.endsWith(ext) && name.size() > ext.size())
            return name.left(name.size() - ext.size());
    }
    static const QRegularExpression reSplit(
        QStringLiteral(R"(^(.*)\.(?:z\d{2,3}|r\d{2,3}|part\d+\.rar|(?:zip|7z|rar)\.\d{3,})$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = reSplit.match(name); m.hasMatch() && !m.captured(1).isEmpty())
        return m.captured(1);

    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot > 0)
        return name.left(dot);
    return name;
}

QVariantList ArchiveHelper::supportedCreateFormats() {
    const bool hasRar = !QStandardPaths::findExecutable(QStringLiteral("rar")).isEmpty();
    const bool has7z = !QStandardPaths::findExecutable(QStringLiteral("7z")).isEmpty()
        || !QStandardPaths::findExecutable(QStringLiteral("7za")).isEmpty()
        || !QStandardPaths::findExecutable(QStringLiteral("7zz")).isEmpty();
    const auto* tr = I18n::instance();
    return {
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("zip") },
            { QStringLiteral("label"), QStringLiteral("ZIP (.zip)") },
            { QStringLiteral("ext"), QStringLiteral(".zip") },
            { QStringLiteral("supportsPassword"), true },
            { QStringLiteral("supportsEncryptNames"), false },
            { QStringLiteral("available"), true },
        },
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("7z") },
            { QStringLiteral("label"), QStringLiteral("7-Zip (.7z)") },
            { QStringLiteral("ext"), QStringLiteral(".7z") },
            { QStringLiteral("supportsPassword"), has7z },
            { QStringLiteral("supportsEncryptNames"), has7z },
            { QStringLiteral("available"), true },
        },
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("tar.gz") },
            { QStringLiteral("label"), QStringLiteral("TAR.GZ (.tar.gz)") },
            { QStringLiteral("ext"), QStringLiteral(".tar.gz") },
            { QStringLiteral("supportsPassword"), false },
            { QStringLiteral("supportsEncryptNames"), false },
            { QStringLiteral("available"), true },
        },
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("tar.zst") },
            { QStringLiteral("label"), QStringLiteral("TAR.ZST (.tar.zst)") },
            { QStringLiteral("ext"), QStringLiteral(".tar.zst") },
            { QStringLiteral("supportsPassword"), false },
            { QStringLiteral("supportsEncryptNames"), false },
            { QStringLiteral("available"), true },
        },
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("tar.bz2") },
            { QStringLiteral("label"), QStringLiteral("TAR.BZ2 (.tar.bz2)") },
            { QStringLiteral("ext"), QStringLiteral(".tar.bz2") },
            { QStringLiteral("supportsPassword"), false },
            { QStringLiteral("supportsEncryptNames"), false },
            { QStringLiteral("available"), true },
        },
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("tar.xz") },
            { QStringLiteral("label"), QStringLiteral("TAR.XZ (.tar.xz)") },
            { QStringLiteral("ext"), QStringLiteral(".tar.xz") },
            { QStringLiteral("supportsPassword"), false },
            { QStringLiteral("supportsEncryptNames"), false },
            { QStringLiteral("available"), true },
        },
        QVariantMap{
            { QStringLiteral("id"), QStringLiteral("rar") },
            { QStringLiteral("label"), QStringLiteral("RAR (.rar)") },
            { QStringLiteral("unavailableHint"), hasRar ? QString() : tr->tr(QStringLiteral("fmt_rar_unavail")) },
            { QStringLiteral("ext"), QStringLiteral(".rar") },
            { QStringLiteral("supportsPassword"), hasRar },
            { QStringLiteral("supportsEncryptNames"), hasRar },
            { QStringLiteral("available"), hasRar },
        },
    };
}

QString ArchiveHelper::formatExtension(const QString& formatId) {
    const QString f = formatId.trimmed().toLower();
    if (f == QLatin1String("7z")) return QStringLiteral(".7z");
    if (f == QLatin1String("tar.gz") || f == QLatin1String("tgz")) return QStringLiteral(".tar.gz");
    if (f == QLatin1String("tar.zst") || f == QLatin1String("tzst")) return QStringLiteral(".tar.zst");
    if (f == QLatin1String("tar.bz2") || f == QLatin1String("tbz2")) return QStringLiteral(".tar.bz2");
    if (f == QLatin1String("tar.xz") || f == QLatin1String("txz")) return QStringLiteral(".tar.xz");
    if (f == QLatin1String("rar")) return QStringLiteral(".rar");
    return QStringLiteral(".zip");
}

void ArchiveHelper::setArchivePassword(const QString& archivePath, const QString& password) {
    QMutexLocker locker(&passMutex());
    const QString clean = QDir::cleanPath(archivePath);
    if (password.isEmpty())
        passStore().remove(clean);
    else
        passStore().insert(clean, password);
}

QString ArchiveHelper::archivePassword(const QString& archivePath) {
    QMutexLocker locker(&passMutex());
    return passStore().value(QDir::cleanPath(archivePath));
}

void ArchiveHelper::clearArchivePassword(const QString& archivePath) {
    QMutexLocker locker(&passMutex());
    passStore().remove(QDir::cleanPath(archivePath));
}

bool ArchiveHelper::hasEncryptedEntries(const QString& archivePath, const QString& password, bool* outHeaderEncrypted) {
    if (outHeaderEncrypted)
        *outHeaderEncrypted = false;
    const QFileInfo fi(archivePath);
    if (!fi.exists() || fi.isDir())
        return false;

    if (is7zOrRarFile(archivePath)) {
        const QString sz = QStandardPaths::findExecutable(QStringLiteral("7z"));
        if (!sz.isEmpty()) {
            QProcess proc;
            proc.setProcessEnvironment(cLocaleEnv());
            proc.start(sz,
                { QStringLiteral("l"), QStringLiteral("-slt"), QStringLiteral("-y"),
                  password.isEmpty() ? QStringLiteral("-p") : (QStringLiteral("-p") + password),
                  QStringLiteral("--"), preferred7zEntryFile(archivePath) });
            proc.closeWriteChannel();
            if (proc.waitForFinished(15000)) {
                const QString outStr = QString::fromUtf8(proc.readAllStandardOutput());
                const QString errStr = QString::fromUtf8(proc.readAllStandardError());
                const QString combined = errStr + QLatin1Char('\n') + outStr;
                if (proc.exitCode() != 0) {
                    if (looksLikePasswordError(combined)) {
                        if (outHeaderEncrypted)
                            *outHeaderEncrypted = true;
                        return true;
                    }
                } else {
                    for (const QString& line : outStr.split(QLatin1Char('\n'))) {
                        if (line.trimmed() == QLatin1String("Encrypted = +"))
                            return true;
                    }
                    return false;
                }
            }
        }
        if (isRarFile(archivePath)) {
            const QString unrar = QStandardPaths::findExecutable(QStringLiteral("unrar"));
            if (!unrar.isEmpty()) {
                QProcess proc;
                proc.setProcessEnvironment(cLocaleEnv());
                proc.start(unrar,
                    { QStringLiteral("lt"), QStringLiteral("-y"),
                      password.isEmpty() ? QStringLiteral("-p-") : (QStringLiteral("-p") + password),
                      QStringLiteral("--"), archivePath });
                proc.closeWriteChannel();
                if (proc.waitForFinished(15000)) {
                    const QString outStr = QString::fromUtf8(proc.readAllStandardOutput());
                    const QString errStr = QString::fromUtf8(proc.readAllStandardError());
                    const QString combined = errStr + QLatin1Char('\n') + outStr;
                    if (proc.exitCode() != 0) {
                        if (looksLikePasswordError(combined)) {
                            if (outHeaderEncrypted)
                                *outHeaderEncrypted = true;
                            return true;
                        }
                    } else {
                        for (const QString& line : outStr.split(QLatin1Char('\n'))) {
                            const int colon = line.indexOf(QLatin1Char(':'));
                            if (colon >= 0 && line.left(colon).trimmed() == QLatin1String("Flags") &&
                                line.mid(colon + 1).contains(QLatin1String("Encrypted"), Qt::CaseInsensitive)) {
                                return true;
                            }
                        }
                        return false;
                    }
                }
            }
        }
    }

#ifdef NEST_HAS_LIBARCHIVE
    struct archive* a = nullptr;
    std::unique_ptr<MultiVolumeReader> mv;
    bool openEnc = false;
    QString openErr;
    if (!openLibArchiveReader(archivePath, password, false, &a, &mv, &openErr, &openEnc)) {
        if (openEnc && outHeaderEncrypted)
            *outHeaderEncrypted = true;
        return openEnc;
    }

    struct archive_entry* entry = nullptr;
    int r = ARCHIVE_OK;
    while ((r = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
        if (archive_entry_is_encrypted(entry) > 0 || archive_entry_is_data_encrypted(entry) > 0 ||
            archive_entry_is_metadata_encrypted(entry) > 0) {
            archive_read_free(a);
            return true;
        }
        archive_read_data_skip(a);
    }

    if (r != ARCHIVE_EOF) {
        const QString err = archiveErrStr(a);
        if (archive_read_has_encrypted_entries(a) > 0 || looksLikePasswordError(err)) {
            if (outHeaderEncrypted)
                *outHeaderEncrypted = true;
            archive_read_free(a);
            return true;
        }
    }
    archive_read_free(a);
#endif
    return false;
}

bool ArchiveHelper::verifyArchivePassword(const QString& archivePath, const QString& password) {
    const QFileInfo fi(archivePath);
    if (!fi.exists() || fi.isDir())
        return false;

    if (is7zOrRarFile(archivePath)) {
        const QString sz = QStandardPaths::findExecutable(QStringLiteral("7z"));
        if (!sz.isEmpty()) {
            QProcess proc;
            proc.setProcessEnvironment(cLocaleEnv());
            proc.start(sz,
                { QStringLiteral("t"), QStringLiteral("-y"),
                  password.isEmpty() ? QStringLiteral("-p") : (QStringLiteral("-p") + password),
                  QStringLiteral("--"), preferred7zEntryFile(archivePath) });
            proc.closeWriteChannel();
            return proc.waitForFinished(30000) && proc.exitCode() == 0;
        }
        if (isRarFile(archivePath)) {
            const QString unrar = QStandardPaths::findExecutable(QStringLiteral("unrar"));
            if (!unrar.isEmpty()) {
                QProcess proc;
                proc.setProcessEnvironment(cLocaleEnv());
                proc.start(unrar,
                    { QStringLiteral("t"), QStringLiteral("-y"),
                      password.isEmpty() ? QStringLiteral("-p-") : (QStringLiteral("-p") + password),
                      QStringLiteral("--"), archivePath });
                proc.closeWriteChannel();
                return proc.waitForFinished(30000) && proc.exitCode() == 0;
            }
        }
        return false;
    }

#ifdef NEST_HAS_LIBARCHIVE
    struct archive* a = nullptr;
    std::unique_ptr<MultiVolumeReader> mv;
    bool openEnc = false;
    QString openErr;
    if (!openLibArchiveReader(archivePath, password, false, &a, &mv, &openErr, &openEnc))
        return false;

    struct archive_entry* entry = nullptr;
    int r = ARCHIVE_OK;
    std::array<char, 65536> buf{};
    while ((r = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
        const mode_t ftype = archive_entry_filetype(entry);
        if (ftype == AE_IFREG &&
            (archive_entry_is_encrypted(entry) > 0 || archive_entry_is_data_encrypted(entry) > 0)) {
            la_ssize_t n = 0;
            while ((n = archive_read_data(a, buf.data(), buf.size())) > 0) {
            }
            if (n < 0) {
                archive_read_free(a);
                return false;
            }
            if (archive_entry_size(entry) > 0) {
                archive_read_free(a);
                return true;
            }
            continue;
        }
        archive_read_data_skip(a);
    }

    archive_read_free(a);
    return r == ARCHIVE_EOF;
#else
    return false;
#endif
}

bool ArchiveHelper::listDirectory(const QString& archivePath, const QString& innerDir, const QString& password,
    QList<ArchiveItemEntry>* outEntries, bool* outNeedsPassword, QString* outError, const std::atomic_bool* cancelFlag) {
    if (outEntries)
        outEntries->clear();
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    const QFileInfo fi(archivePath);
    if (!fi.exists() || fi.isDir()) {
        if (outError)
            *outError = QStringLiteral("Archive not found: %1").arg(archivePath);
        return false;
    }

    QString cleanDir;
    if (!sanitizeInnerPath(innerDir, &cleanDir)) {
        if (outError)
            *outError = QStringLiteral("Invalid archive path");
        return false;
    }

#ifdef NEST_HAS_LIBARCHIVE
    const QString absClean = fi.absoluteFilePath();
    const QString prefix = cleanDir.isEmpty() ? QString() : (cleanDir + QLatin1Char('/'));
    const bool allowRaw = isSingleStreamCompressedFile(archivePath) && cleanDir.isEmpty();

    auto tryLibarchiveList = [&](bool rawMode, bool* outSawHeader, bool* outEnc) -> bool {
        if (outSawHeader)
            *outSawHeader = false;
        if (outEnc)
            *outEnc = false;

        struct archive* a = nullptr;
        std::unique_ptr<MultiVolumeReader> mv;
        bool openEnc = false;
        QString openErr;
        if (!openLibArchiveReader(archivePath, password, rawMode, &a, &mv, &openErr, &openEnc)) {
            if (openEnc && outEnc)
                *outEnc = true;
            if (outError)
                *outError = openErr;
            return false;
        }

        QHash<QString, ArchiveItemEntry> dedup;
        struct archive_entry* entry = nullptr;
        bool headerEncrypted = openEnc;
        QString readErr;
        int r = ARCHIVE_OK;

        while ((r = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
            if (outSawHeader)
                *outSawHeader = true;
            if (cancelFlag && cancelFlag->load()) {
                archive_read_free(a);
                return false;
            }
            const bool isEnc = archive_entry_is_encrypted(entry) > 0;
            if (isEnc)
                headerEncrypted = true;

            const QString rawPath = rawMode
                ? strippedSingleStreamName(fi.fileName())
                : QString::fromUtf8(archive_entry_pathname_utf8(entry));
            QString norm;
            if (!sanitizeInnerPath(rawPath, &norm) || norm.isEmpty())
                continue;

            if (!prefix.isEmpty() && !norm.startsWith(prefix))
                continue;

            const QString rel = prefix.isEmpty() ? norm : norm.mid(prefix.size());
            if (rel.isEmpty())
                continue;

            const int slash = rel.indexOf(QLatin1Char('/'));
            const bool synthDir = (slash >= 0);
            const QString childName = synthDir ? rel.left(slash) : rel;
            const QString childInner = prefix + childName;
            const bool entryIsDir = !rawMode && (synthDir || (archive_entry_filetype(entry) == AE_IFDIR));
            const qint64 entrySize = entryIsDir
                ? 0
                : std::max<qint64>(0, static_cast<qint64>(archive_entry_size(entry)));
            QDateTime entryMtime;
            if (archive_entry_mtime_is_set(entry))
                entryMtime = QDateTime::fromSecsSinceEpoch(archive_entry_mtime(entry));

            auto it = dedup.find(childName);
            if (it == dedup.end()) {
                ArchiveItemEntry item;
                item.name = childName;
                item.innerPath = childInner;
                item.uri = makeArchiveUri(absClean, childInner);
                item.isDir = entryIsDir;
                item.isSymlink = !rawMode && !synthDir && (archive_entry_filetype(entry) == AE_IFLNK);
                item.isEncrypted = isEnc;
                item.size = entrySize;
                item.modified = entryMtime;
                dedup.insert(childName, item);
            } else {
                if (entryIsDir && !synthDir) {
                    it->isDir = true;
                    it->size = 0;
                    if (entryMtime.isValid())
                        it->modified = entryMtime;
                }
                if (isEnc)
                    it->isEncrypted = true;
            }
            archive_read_data_skip(a);
        }

        if (r != ARCHIVE_EOF) {
            readErr = archiveErrStr(a);
            if (archive_read_has_encrypted_entries(a) > 0 || looksLikePasswordError(readErr))
                headerEncrypted = true;
        }
        archive_read_free(a);

        if (outEnc)
            *outEnc = headerEncrypted;

        if (dedup.isEmpty() && headerEncrypted) {
            if (outNeedsPassword)
                *outNeedsPassword = true;
            if (outError) {
                *outError = readErr.isEmpty()
                    ? I18n::instance()->tr(password.isEmpty() ? QStringLiteral("archive_pass_title") : QStringLiteral("archive_wrong_pass"))
                    : readErr;
            }
            return false;
        }
        if (r != ARCHIVE_EOF && dedup.isEmpty() && !readErr.isEmpty()) {
            if (outError)
                *outError = readErr;
            return false;
        }

        if (outEntries)
            *outEntries = dedup.values();
        return true;
    };

    QList<ArchiveItemEntry> cliEntries;
    if (is7zOrRarFile(archivePath)) {
        if (listDirectoryWith7z(archivePath, cleanDir, password, &cliEntries, outNeedsPassword, outError, cancelFlag)) {
            if (outEntries)
                *outEntries = std::move(cliEntries);
            return true;
        }
        if (outNeedsPassword && *outNeedsPassword)
            return false;
        if (isRarFile(archivePath)) {
            cliEntries.clear();
            if (listDirectoryWithUnrar(archivePath, cleanDir, password, &cliEntries, outNeedsPassword, outError, cancelFlag)) {
                if (outEntries)
                    *outEntries = std::move(cliEntries);
                return true;
            }
            if (outNeedsPassword && *outNeedsPassword)
                return false;
        }
    }

    bool sawHeader = false;
    bool headerEnc = false;
    if (tryLibarchiveList(false, &sawHeader, &headerEnc))
        return true;

    if (cancelFlag && cancelFlag->load())
        return false;

    if (allowRaw && !sawHeader && !headerEnc) {
        if (outError)
            outError->clear();
        if (tryLibarchiveList(true, &sawHeader, &headerEnc))
            return true;
    }

    // Fallback to 7z for split volumes or formats unsupported by libarchive
    if (!is7zOrRarFile(archivePath)) {
        cliEntries.clear();
        if (listDirectoryWith7z(archivePath, cleanDir, password, &cliEntries, outNeedsPassword, outError, cancelFlag)) {
            if (outEntries)
                *outEntries = std::move(cliEntries);
            return true;
        }
    }
    return false;
#else
    QList<ArchiveItemEntry> cliEntries;
    if (listDirectoryWith7z(archivePath, cleanDir, password, &cliEntries, outNeedsPassword, outError, cancelFlag)) {
        if (outEntries)
            *outEntries = std::move(cliEntries);
        return true;
    }
    if (isRarFile(archivePath) && (!outNeedsPassword || !*outNeedsPassword)) {
        if (listDirectoryWithUnrar(archivePath, cleanDir, password, &cliEntries, outNeedsPassword, outError, cancelFlag)) {
            if (outEntries)
                *outEntries = std::move(cliEntries);
            return true;
        }
    }
    return false;
#endif
}

bool ArchiveHelper::extractSingleFileToTemp(const QString& archivePath, const QString& innerPath, const QString& password,
    QString* outTempPath, bool* outNeedsPassword, QString* outError) {
    if (outTempPath)
        outTempPath->clear();
    if (outNeedsPassword)
        *outNeedsPassword = false;
    if (outError)
        outError->clear();

    QString targetInner;
    if (!sanitizeInnerPath(innerPath, &targetInner) || targetInner.isEmpty()) {
        if (outError)
            *outError = QStringLiteral("Invalid inner path");
        return false;
    }

    const QString tmpBase = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/nest_archive");
    const QByteArray h = QCryptographicHash::hash((archivePath + QLatin1Char('!') + targetInner).toUtf8(), QCryptographicHash::Md5).toHex();
    const QString dstDir = tmpBase + QLatin1Char('/') + QString::fromLatin1(h);
    QDir().mkpath(dstDir);

    std::atomic_bool neverCancel{ false };
    QString err;
    bool needsPw = false;
    if (!extractMatchedInternal(archivePath, dstDir, password, QString(), { targetInner }, neverCancel,
            nullptr, nullptr, &needsPw, &err)) {
        if (outNeedsPassword)
            *outNeedsPassword = needsPw;
        if (outError)
            *outError = err;
        return false;
    }

    const QString fileName = QFileInfo(targetInner).fileName();
    const QString dstFile = dstDir + QLatin1Char('/') + fileName;
    if (!QFileInfo::exists(dstFile)) {
        if (outError)
            *outError = QStringLiteral("Entry not found");
        return false;
    }
    if (outTempPath)
        *outTempPath = dstFile;
    return true;
}

bool ArchiveHelper::compressFiles(const QStringList& sources, const QString& destArchivePath, const QString& formatId,
    const QString& password, bool encryptNames, const std::atomic_bool& cancelFlag, const ProgressCb& onProgress, QString* outError) {
    if (outError)
        outError->clear();
    if (sources.isEmpty()) {
        if (outError)
            *outError = QStringLiteral("No input files selected");
        return false;
    }

    const QString fmt = formatId.trimmed().toLower();
    if (fmt == QLatin1String("rar")) {
        const QString rarExe = QStandardPaths::findExecutable(QStringLiteral("rar"));
        if (rarExe.isEmpty()) {
            if (outError)
                *outError = I18n::instance()->tr(QStringLiteral("fmt_rar_unavail"));
            return false;
        }
        QDir().mkpath(QFileInfo(destArchivePath).absolutePath());
        const QString baseDir = QFileInfo(sources.first()).absolutePath();
        QStringList args{ QStringLiteral("a"), QStringLiteral("-r"), QStringLiteral("-ep1") };
        if (!password.isEmpty())
            args.append((encryptNames ? QStringLiteral("-hp") : QStringLiteral("-p")) + password);
        args.append(destArchivePath);
        for (const QString& src : sources)
            args.append(QDir(baseDir).relativeFilePath(src));
        QProcess proc;
        proc.setWorkingDirectory(baseDir);
        proc.start(rarExe, args);
        while (!proc.waitForFinished(100)) {
            if (cancelFlag.load()) {
                proc.kill();
                proc.waitForFinished(500);
                QFile::remove(destArchivePath);
                return false;
            }
        }
        if (proc.exitCode() != 0) {
            if (outError)
                *outError = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            QFile::remove(destArchivePath);
            return false;
        }
        return true;
    }

    if (fmt == QLatin1String("7z") && !password.isEmpty()) {
        QString szExe = QStandardPaths::findExecutable(QStringLiteral("7z"));
        if (szExe.isEmpty())
            szExe = QStandardPaths::findExecutable(QStringLiteral("7za"));
        if (szExe.isEmpty())
            szExe = QStandardPaths::findExecutable(QStringLiteral("7zz"));
        if (szExe.isEmpty()) {
            if (outError)
                *outError = QStringLiteral("7z utility is required for encrypted 7-Zip archives");
            return false;
        }
        QDir().mkpath(QFileInfo(destArchivePath).absolutePath());
        QFile::remove(destArchivePath);
        const QString baseDir = QFileInfo(sources.first()).absolutePath();
        QStringList args{
            QStringLiteral("a"),
            QStringLiteral("-t7z"),
            QStringLiteral("-y"),
            QStringLiteral("-p") + password,
            encryptNames ? QStringLiteral("-mhe=on") : QStringLiteral("-mhe=off"),
            destArchivePath
        };
        for (const QString& src : sources) {
            const QString srcDir = QFileInfo(src).absolutePath();
            args.append(srcDir == baseDir ? QDir(baseDir).relativeFilePath(src) : src);
        }
        QProcess proc;
        proc.setWorkingDirectory(baseDir);
        proc.start(szExe, args);
        while (!proc.waitForFinished(100)) {
            if (cancelFlag.load()) {
                proc.kill();
                proc.waitForFinished(500);
                QFile::remove(destArchivePath);
                return false;
            }
        }
        if (proc.exitCode() != 0) {
            if (outError) {
                const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
                *outError = err.isEmpty() ? QString::fromUtf8(proc.readAllStandardOutput()).trimmed() : err;
            }
            QFile::remove(destArchivePath);
            return false;
        }
        if (onProgress)
            onProgress(QFileInfo(destArchivePath).fileName(), 1.0, 1, 1);
        return true;
    }

#ifdef NEST_HAS_LIBARCHIVE
    QList<CompressItem> items;
    qint64 totalBytes = 0;
    for (const QString& s : sources) {
        if (cancelFlag.load())
            return false;
        const QFileInfo fi(s);
        if (!fi.exists() && !fi.isSymLink())
            continue;
        collectCompressItems(fi.filePath(), fi.fileName(), items, totalBytes, cancelFlag);
    }
    if (cancelFlag.load())
        return false;
    if (items.isEmpty()) {
        if (outError)
            *outError = QStringLiteral("No readable input files");
        return false;
    }

    QDir().mkpath(QFileInfo(destArchivePath).absolutePath());

    struct archive* a = archive_write_new();
    int fmtRc = ARCHIVE_FAILED;
    const bool useZipCrypt = (fmt == QLatin1String("zip") && !password.isEmpty());
    if (fmt == QLatin1String("zip")) {
        fmtRc = archive_write_set_format_zip(a);
        if (fmtRc == ARCHIVE_OK && useZipCrypt) {
            if (archive_write_set_options(a, "zip:encryption=aes256") != ARCHIVE_OK)
                archive_write_set_options(a, "zip:encryption=traditional");
            const QByteArray pw = password.toUtf8();
            archive_write_set_passphrase(a, pw.constData());
        }
    } else if (fmt == QLatin1String("7z")) {
        fmtRc = archive_write_set_format_7zip(a);
    } else if (fmt == QLatin1String("tar.gz") || fmt == QLatin1String("tgz")) {
        fmtRc = archive_write_set_format_pax_restricted(a);
        if (fmtRc == ARCHIVE_OK)
            fmtRc = archive_write_add_filter_gzip(a);
    } else if (fmt == QLatin1String("tar.zst") || fmt == QLatin1String("tzst")) {
        fmtRc = archive_write_set_format_pax_restricted(a);
        if (fmtRc == ARCHIVE_OK)
            fmtRc = archive_write_add_filter_zstd(a);
    } else if (fmt == QLatin1String("tar.bz2") || fmt == QLatin1String("tbz2")) {
        fmtRc = archive_write_set_format_pax_restricted(a);
        if (fmtRc == ARCHIVE_OK)
            fmtRc = archive_write_add_filter_bzip2(a);
    } else if (fmt == QLatin1String("tar.xz") || fmt == QLatin1String("txz")) {
        fmtRc = archive_write_set_format_pax_restricted(a);
        if (fmtRc == ARCHIVE_OK)
            fmtRc = archive_write_add_filter_xz(a);
    } else {
        fmtRc = archive_write_set_format_zip(a);
    }

    if (fmtRc != ARCHIVE_OK) {
        if (outError)
            *outError = archiveErrStr(a);
        archive_write_free(a);
        return false;
    }

    const QByteArray dstNative = QFile::encodeName(destArchivePath);
    if (archive_write_open_filename(a, dstNative.constData()) != ARCHIVE_OK) {
        if (outError)
            *outError = archiveErrStr(a);
        archive_write_free(a);
        return false;
    }

    qint64 bytesDone = 0;
    std::array<char, 65536> buf{};
    bool ok = true;

    for (int i = 0; i < items.size(); ++i) {
        if (cancelFlag.load()) {
            ok = false;
            break;
        }
        const CompressItem& item = items.at(i);
        struct archive_entry* entry = archive_entry_new();
        const QByteArray relUtf8 = item.relPath.toUtf8();
        archive_entry_set_pathname_utf8(entry, relUtf8.constData());
        archive_entry_set_size(entry, item.size);
        if (item.mtime.isValid())
            archive_entry_set_mtime(entry, item.mtime.toSecsSinceEpoch(), 0);

        if (item.isDir) {
            archive_entry_set_filetype(entry, AE_IFDIR);
            archive_entry_set_perm(entry, 0755);
        } else if (item.isSymlink) {
            archive_entry_set_filetype(entry, AE_IFLNK);
            archive_entry_set_perm(entry, 0777);
            const QByteArray tgt = item.linkTarget.toUtf8();
            archive_entry_set_symlink_utf8(entry, tgt.constData());
        } else {
            archive_entry_set_filetype(entry, AE_IFREG);
            archive_entry_set_perm(entry, static_cast<mode_t>(item.mode));
            if (useZipCrypt)
                archive_entry_set_is_data_encrypted(entry, 1);
        }

        if (archive_write_header(a, entry) != ARCHIVE_OK) {
            if (outError)
                *outError = archiveErrStr(a);
            archive_entry_free(entry);
            ok = false;
            break;
        }
        archive_entry_free(entry);

        if (!item.isDir && !item.isSymlink && item.size > 0) {
            QFile in(item.fsPath);
            if (!in.open(QIODevice::ReadOnly)) {
                if (outError)
                    *outError = in.errorString();
                ok = false;
                break;
            }
            while (!in.atEnd()) {
                if (cancelFlag.load()) {
                    ok = false;
                    break;
                }
                const qint64 n = in.read(buf.data(), static_cast<qint64>(buf.size()));
                if (n < 0) {
                    if (outError)
                        *outError = in.errorString();
                    ok = false;
                    break;
                }
                if (n > 0) {
                    const la_ssize_t written = archive_write_data(a, buf.data(), static_cast<size_t>(n));
                    if (written < 0) {
                        if (outError)
                            *outError = archiveErrStr(a);
                        ok = false;
                        break;
                    }
                    bytesDone += n;
                    if (onProgress && totalBytes > 0) {
                        onProgress(item.relPath, std::clamp(static_cast<qreal>(bytesDone) / static_cast<qreal>(totalBytes), 0.0, 1.0),
                            bytesDone, totalBytes);
                    }
                }
            }
            if (!ok)
                break;
        }
        if (onProgress && totalBytes == 0) {
            onProgress(item.relPath, static_cast<qreal>(i + 1) / static_cast<qreal>(items.size()), i + 1, items.size());
        }
    }

    if (ok) {
        if (archive_write_close(a) != ARCHIVE_OK) {
            if (outError)
                *outError = archiveErrStr(a);
            ok = false;
        }
    } else {
        archive_write_fail(a);
    }
    archive_write_free(a);

    if (!ok || cancelFlag.load()) {
        QFile::remove(destArchivePath);
        return false;
    }
    return true;
#else
    Q_UNUSED(sources);
    Q_UNUSED(destArchivePath);
    Q_UNUSED(password);
    Q_UNUSED(encryptNames);
    Q_UNUSED(cancelFlag);
    Q_UNUSED(onProgress);
    if (outError)
        *outError = QStringLiteral("Archive support unavailable");
    return false;
#endif
}

bool ArchiveHelper::extractArchive(const QString& archivePath, const QString& destDir, const QString& password,
    const QString& innerSubPath, const std::atomic_bool& cancelFlag, const ProgressCb& onProgress,
    const ConflictCb& onConflict, bool* outNeedsPassword, QString* outError) {
    return extractMatchedInternal(archivePath, destDir, password, innerSubPath, {}, cancelFlag,
        onProgress, onConflict, outNeedsPassword, outError);
}

bool ArchiveHelper::extractArchiveEntries(const QString& archivePath, const QStringList& innerPaths,
    const QString& destDir, const QString& password, const std::atomic_bool& cancelFlag,
    const ProgressCb& onProgress, const ConflictCb& onConflict, bool* outNeedsPassword,
    QString* outError) {
    if (innerPaths.isEmpty())
        return extractArchive(archivePath, destDir, password, QString(), cancelFlag, onProgress, onConflict,
            outNeedsPassword, outError);
    return extractMatchedInternal(archivePath, destDir, password, QString(), innerPaths, cancelFlag,
        onProgress, onConflict, outNeedsPassword, outError);
}

} // namespace nest::core
