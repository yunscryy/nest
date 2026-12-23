#include "portalservice.hpp"

#include <qcoreapplication.h>
#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qmimedatabase.h>
#include <qset.h>
#include <qstandardpaths.h>
#include <qurl.h>
#include <quuid.h>

namespace nest::core {

namespace {

constexpr QLatin1StringView kPortalServiceName("org.freedesktop.impl.portal.desktop.nest");
constexpr QLatin1StringView kPortalObjectPath("/org/freedesktop/portal/desktop");

QStringList decodeSaveFilesOption(const QVariant& filesVar) {
    QStringList out;
    auto extractName = [](QByteArray ba) {
        const int nul = ba.indexOf('\0');
        if (nul >= 0)
            ba.truncate(nul);
        return QFileInfo(QFile::decodeName(ba)).fileName();
    };

    if (filesVar.userType() == qMetaTypeId<QDBusArgument>()) {
        const auto arg = qvariant_cast<QDBusArgument>(filesVar);
        arg.beginArray();
        while (!arg.atEnd()) {
            QByteArray ba;
            arg >> ba;
            const QString n = extractName(ba);
            if (!n.isEmpty())
                out.append(n);
        }
        arg.endArray();
    } else if (filesVar.canConvert<QVariantList>()) {
        for (const QVariant& item : filesVar.toList()) {
            const QString n = extractName(item.toByteArray());
            if (!n.isEmpty())
                out.append(n);
        }
    }
    return out;
}

void collectMimeExtensions(const QString& mimePattern, QMimeDatabase& db, QStringList* outExts, bool* outWildcard) {
    QString pat = mimePattern.trimmed().toLower();
    const int semi = pat.indexOf(QLatin1Char(';'));
    if (semi >= 0)
        pat.truncate(semi);
    pat = pat.trimmed();
    if (pat.isEmpty())
        return;
    if (pat == QLatin1String("*") || pat == QLatin1String("*/*") || pat == QLatin1String("application/octet-stream")) {
        *outWildcard = true;
        return;
    }
    if (pat.endsWith(QLatin1String("/*"))) {
        const QString prefix = pat.chopped(1); // e.g. "image/"
        const QList<QMimeType> all = db.allMimeTypes();
        for (const QMimeType& mt : all) {
            if (mt.name().startsWith(prefix)) {
                for (const QString& s : mt.suffixes())
                    outExts->append(s.toLower());
            }
        }
        return;
    }
    const QMimeType mt = db.mimeTypeForName(pat);
    if (mt.isValid()) {
        for (const QString& s : mt.suffixes())
            outExts->append(s.toLower());
    }
}

void splitGlobTokensAndCollect(const QString& globPattern, QStringList* outExts, bool* outWildcard) {
    const QStringList tokens = globPattern.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& tok : tokens)
        PortalService::normalizeGlobPattern(tok, outExts, outWildcard);
}

QList<PortalService::PortalFilterGroup> decodePortalFilterList(const QVariant& filtersVariant) {
    QList<PortalService::PortalFilterGroup> groups;
    if (!filtersVariant.isValid())
        return groups;

    if (filtersVariant.userType() == qMetaTypeId<QDBusArgument>()) {
        const auto outer = qvariant_cast<QDBusArgument>(filtersVariant);
        outer.beginArray();
        while (!outer.atEnd()) {
            PortalService::PortalFilterGroup grp;
            outer.beginStructure();
            outer >> grp.label;
            outer.beginArray();
            while (!outer.atEnd()) {
                PortalService::PortalFilterRule rule;
                outer.beginStructure();
                outer >> rule.type >> rule.pattern;
                outer.endStructure();
                grp.rules.append(rule);
            }
            outer.endArray();
            outer.endStructure();
            groups.append(grp);
        }
        outer.endArray();
    }
    return groups;
}

bool decodeSinglePortalFilter(const QVariant& filterVar, PortalService::PortalFilterGroup* outGroup) {
    if (!filterVar.isValid() || filterVar.userType() != qMetaTypeId<QDBusArgument>())
        return false;
    const auto arg = qvariant_cast<QDBusArgument>(filterVar);
    arg.beginStructure();
    arg >> outGroup->label;
    arg.beginArray();
    while (!arg.atEnd()) {
        PortalService::PortalFilterRule rule;
        arg.beginStructure();
        arg >> rule.type >> rule.pattern;
        arg.endStructure();
        outGroup->rules.append(rule);
    }
    arg.endArray();
    arg.endStructure();
    return !outGroup->label.trimmed().isEmpty();
}

bool evaluatePortalGroup(const PortalService::PortalFilterGroup& grp, QMimeDatabase& db, QString* outLabel,
    QStringList* outExts, bool* outWildcard) {
    QString label = grp.label;
    label = label.replace(QLatin1Char('|'), QLatin1Char('/')).replace(QLatin1Char(';'), QLatin1Char(',')).trimmed();
    if (label.isEmpty())
        return false;

    QStringList exts;
    bool wildcard = false;
    for (const PortalService::PortalFilterRule& rule : grp.rules) {
        if (rule.type == 0)
            splitGlobTokensAndCollect(rule.pattern, &exts, &wildcard);
        else if (rule.type == 1)
            collectMimeExtensions(rule.pattern, db, &exts, &wildcard);
    }

    QStringList deduped;
    QSet<QString> seen;
    for (const QString& e : std::as_const(exts)) {
        if (!seen.contains(e)) {
            seen.insert(e);
            deduped.append(e);
        }
    }

    *outLabel = label;
    *outExts = std::move(deduped);
    *outWildcard = wildcard;
    return true;
}

} // namespace

QString PortalService::collapseCaseBrackets(const QString& pattern) {
    QString out;
    out.reserve(pattern.size());
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar ch = pattern.at(i);
        if (ch == QLatin1Char('[')) {
            const int close = pattern.indexOf(QLatin1Char(']'), i + 1);
            if (close > i + 1) {
                const QString inside = pattern.mid(i + 1, close - i - 1);
                bool sameCaseInsensitiveChar = !inside.isEmpty() && !inside.startsWith(QLatin1Char('^'))
                    && !inside.startsWith(QLatin1Char('!')) && !inside.contains(QLatin1Char('-'));
                const QChar targetLow = sameCaseInsensitiveChar ? inside.at(0).toLower() : QChar();
                if (sameCaseInsensitiveChar) {
                    for (const QChar c : inside) {
                        if (c.toLower() != targetLow || !c.isLetterOrNumber()) {
                            sameCaseInsensitiveChar = false;
                            break;
                        }
                    }
                }
                if (sameCaseInsensitiveChar) {
                    out.append(targetLow);
                    i = close;
                    continue;
                }
            }
        }
        out.append(ch);
    }
    return out;
}

void PortalService::normalizeGlobPattern(const QString& globPattern, QStringList* outExts, bool* outWildcard) {
    const QString g = collapseCaseBrackets(globPattern.trimmed()).toLower();
    if (g.isEmpty())
        return;
    if (g == QLatin1String("*") || g == QLatin1String("*.*")) {
        *outWildcard = true;
        return;
    }
    if (g.startsWith(QLatin1String("*."))) {
        const QString tail = g.mid(2);
        if (!tail.isEmpty() && !tail.contains(QLatin1Char('*')) && !tail.contains(QLatin1Char('?'))
            && !tail.contains(QLatin1Char('[')) && !tail.contains(QLatin1Char(']'))) {
            outExts->append(tail);
            return;
        }
    }
    if (!g.contains(QLatin1Char('*')) && !g.contains(QLatin1Char('?'))
        && !g.contains(QLatin1Char('[')) && !g.contains(QLatin1Char(']'))) {
        QString stripped = g;
        while (stripped.startsWith(QLatin1Char('.')))
            stripped.remove(0, 1);
        if (!stripped.isEmpty())
            outExts->append(stripped);
        return;
    }
    outExts->append(QStringLiteral("glob:") + g);
}

PortalRequestAdaptor::PortalRequestAdaptor(PortalRequestObject* req)
    : QDBusAbstractAdaptor(req), m_req(req) {}

void PortalRequestAdaptor::Close() {
    if (m_req)
        m_req->abortFromRemote();
}

PortalRequestObject::PortalRequestObject(PortalService* service, QString objectPath, QDBusMessage dbusMsg, QString resultFile)
    : QObject(service)
    , m_service(service)
    , m_objectPath(std::move(objectPath))
    , m_dbusMsg(std::move(dbusMsg))
    , m_resultFile(std::move(resultFile)) {
    new PortalRequestAdaptor(this);
}

PortalRequestObject::~PortalRequestObject() {
    if (!m_resultFile.isEmpty())
        QFile::remove(m_resultFile);
}

void PortalRequestObject::attachProcess(QProcess* proc) {
    m_process = proc;
}

void PortalRequestObject::finish(uint responseCode, const QVariantMap& results) {
    if (m_finished)
        return;
    m_finished = true;

    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.unregisterObject(m_objectPath);

    QDBusMessage reply = m_dbusMsg.createReply({
        QVariant::fromValue(responseCode),
        QVariant::fromValue(results),
    });
    bus.send(reply);

    if (!m_resultFile.isEmpty())
        QFile::remove(m_resultFile);
    if (m_service)
        m_service->onRequestDestroyed(m_objectPath);
    deleteLater();
}

void PortalRequestObject::abortFromRemote() {
    if (m_finished)
        return;
    if (m_process && m_process->state() != QProcess::NotRunning) {
        m_process->terminate();
        if (!m_process->waitForFinished(300))
            m_process->kill();
    }
    finish(2u, {});
}

PortalFileChooserAdaptor::PortalFileChooserAdaptor(PortalService* service)
    : QDBusAbstractAdaptor(service), m_service(service) {}

uint PortalFileChooserAdaptor::OpenFile(const QDBusObjectPath& handle, const QString& app_id, const QString& parent_window,
    const QString& title, const QVariantMap& options, QVariantMap& results) {
    Q_UNUSED(app_id);
    Q_UNUSED(results);
    const bool directory = options.value(QStringLiteral("directory"), false).toBool();
    const bool multiple = options.value(QStringLiteral("multiple"), false).toBool();
    return m_service->launchDialog(QStringLiteral("open"), handle, parent_window, title, options, directory, multiple, {});
}

uint PortalFileChooserAdaptor::SaveFile(const QDBusObjectPath& handle, const QString& app_id, const QString& parent_window,
    const QString& title, const QVariantMap& options, QVariantMap& results) {
    Q_UNUSED(app_id);
    Q_UNUSED(results);
    return m_service->launchDialog(QStringLiteral("save"), handle, parent_window, title, options, false, false, {});
}

uint PortalFileChooserAdaptor::SaveFiles(const QDBusObjectPath& handle, const QString& app_id, const QString& parent_window,
    const QString& title, const QVariantMap& options, QVariantMap& results) {
    Q_UNUSED(app_id);
    Q_UNUSED(results);
    const QStringList fileNames = decodeSaveFilesOption(options.value(QStringLiteral("files")));
    return m_service->launchDialog(QStringLiteral("open"), handle, parent_window, title, options, true, false, fileNames);
}

PortalService::PortalService(QObject* parent)
    : QObject(parent) {
    new PortalFileChooserAdaptor(this);
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(15000);
    connect(&m_idleTimer, &QTimer::timeout, this, [this]() {
        if (m_requests.isEmpty())
            QCoreApplication::quit();
    });
}

PortalService::~PortalService() {
    const auto keys = m_requests.keys();
    for (const QString& k : keys) {
        if (auto* req = m_requests.take(k))
            req->abortFromRemote();
    }
    if (m_registered) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterObject(kPortalObjectPath);
        bus.unregisterService(kPortalServiceName);
    }
}

bool PortalService::start() {
    if (m_registered)
        return true;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    if (!bus.registerObject(kPortalObjectPath, this))
        return false;
    if (!bus.registerService(kPortalServiceName)) {
        bus.unregisterObject(kPortalObjectPath);
        return false;
    }
    m_registered = true;
    m_idleTimer.start();
    return true;
}

QString PortalService::stripMnemonic(const QString& label) {
    QString out;
    out.reserve(label.size());
    for (int i = 0; i < label.size(); ++i) {
        if (label.at(i) == QLatin1Char('_')) {
            if (i + 1 < label.size() && label.at(i + 1) == QLatin1Char('_')) {
                out.append(QLatin1Char('_'));
                ++i;
            }
            continue;
        }
        out.append(label.at(i));
    }
    return out.trimmed();
}

QString PortalService::decodePortalPathBytes(const QVariant& value) {
    QByteArray ba = value.toByteArray();
    const int nul = ba.indexOf('\0');
    if (nul >= 0)
        ba.truncate(nul);
    if (ba.isEmpty())
        return {};
    return QFile::decodeName(ba);
}

QString PortalService::formatPortalFilterGroups(const QList<PortalFilterGroup>& groups) {
    if (groups.isEmpty())
        return {};

    QMimeDatabase db;
    QStringList filterSpecs;

    for (const PortalFilterGroup& grp : groups) {
        QString label;
        QStringList deduped;
        bool wildcard = false;
        if (!evaluatePortalGroup(grp, db, &label, &deduped, &wildcard))
            continue;
        if (wildcard || deduped.isEmpty())
            continue;
        filterSpecs.append(label + QLatin1Char('|') + deduped.join(QLatin1Char(',')));
    }
    return filterSpecs.join(QLatin1Char(';'));
}

QString PortalService::parsePortalFilters(const QVariant& filtersVariant) {
    return formatPortalFilterGroups(decodePortalFilterList(filtersVariant));
}

int PortalService::resolveInitialFilterIndex(const QVariant& filtersVariant, const QVariant& currentFilterVariant,
    int formattedGroupCount) {
    const QList<PortalFilterGroup> groups = decodePortalFilterList(filtersVariant);
    QMimeDatabase db;

    struct KeptGroup {
        QString cleanLabel;
        QStringList exts;
    };
    QList<KeptGroup> kept;
    bool firstRawWasWildcard = false;
    bool checkedFirst = false;

    for (const PortalFilterGroup& grp : groups) {
        QString label;
        QStringList exts;
        bool wildcard = false;
        if (!evaluatePortalGroup(grp, db, &label, &exts, &wildcard))
            continue;
        if (!checkedFirst) {
            checkedFirst = true;
            firstRawWasWildcard = wildcard;
        }
        if (wildcard || exts.isEmpty())
            continue;
        kept.append({ label, exts });
    }

    PortalFilterGroup cur;
    if (decodeSinglePortalFilter(currentFilterVariant, &cur)) {
        QString curLabel;
        QStringList curExts;
        bool curWildcard = false;
        if (evaluatePortalGroup(cur, db, &curLabel, &curExts, &curWildcard)) {
            if (curWildcard)
                return std::max(0, formattedGroupCount);
            for (int i = 0; i < kept.size(); ++i) {
                if (kept.at(i).cleanLabel == curLabel || (!curExts.isEmpty() && kept.at(i).exts == curExts))
                    return i;
            }
        }
    }

    if (firstRawWasWildcard && formattedGroupCount > 0)
        return formattedGroupCount;
    return 0;
}

uint PortalService::launchDialog(const QString& mode, const QDBusObjectPath& handle, const QString& parentWindow,
    const QString& title, const QVariantMap& options, bool directoryOverride, bool multipleOverride,
    const QStringList& saveFileNames) {
    if (!calledFromDBus())
        return 1u;

    setDelayedReply(true);
    const QDBusMessage msg = message();

    const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString resultFile = tmpDir + QStringLiteral("/nest-portal-")
        + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".txt");

    QStringList args;
    args.append(mode == QLatin1String("save") ? QStringLiteral("--save") : QStringLiteral("--open"));
    if (multipleOverride)
        args.append(QStringLiteral("--multiple"));
    if (directoryOverride)
        args.append(QStringLiteral("--directory"));

    const QString cleanParent = parentWindow.trimmed();
    if (!cleanParent.isEmpty()) {
        args.append(QStringLiteral("--parent-window"));
        args.append(cleanParent);
    }

    const QString cleanTitle = title.trimmed();
    if (!cleanTitle.isEmpty()) {
        args.append(QStringLiteral("--title"));
        args.append(cleanTitle);
    }

    const QString acceptLabel = stripMnemonic(options.value(QStringLiteral("accept_label")).toString());
    if (!acceptLabel.isEmpty()) {
        args.append(QStringLiteral("--accept-label"));
        args.append(acceptLabel);
    }

    QString lastOpenDir;
    QString lastSaveDir;
    {
        QString cfgHome = qEnvironmentVariable("XDG_CONFIG_HOME");
        if (cfgHome.isEmpty())
            cfgHome = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
        if (cfgHome.isEmpty())
            cfgHome = QDir::homePath() + QStringLiteral("/.config");
        QFile sf(cfgHome + QStringLiteral("/nest/settings.json"));
        if (sf.exists() && sf.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(sf.readAll());
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                lastOpenDir = obj.value(QStringLiteral("lastPickerOpenDir")).toString().trimmed();
                lastSaveDir = obj.value(QStringLiteral("lastPickerSaveDir")).toString().trimmed();
            }
        }
    }

    QString suggestedName = options.value(QStringLiteral("current_name")).toString().trimmed();
    QString initialFolder;
    if (mode == QLatin1String("save")) {
        if (!lastSaveDir.isEmpty() && QFileInfo(lastSaveDir).isDir()) {
            initialFolder = lastSaveDir;
        } else {
            const QString dlDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            initialFolder = (!dlDir.isEmpty() && QFileInfo::exists(dlDir)) ? dlDir : QDir::homePath();
        }
        if (suggestedName.isEmpty() && options.contains(QStringLiteral("current_file"))) {
            const QString curFile = decodePortalPathBytes(options.value(QStringLiteral("current_file")));
            if (!curFile.isEmpty())
                suggestedName = QFileInfo(curFile).fileName();
        }
    } else {
        if (!lastOpenDir.isEmpty() && QFileInfo(lastOpenDir).isDir())
            initialFolder = lastOpenDir;
        else
            initialFolder = QDir::homePath();
    }

    if (!suggestedName.isEmpty()) {
        args.append(QStringLiteral("--suggested-name"));
        args.append(suggestedName);
    }

    const QVariant filtersVar = options.value(QStringLiteral("filters"));
    const QString filterSpec = parsePortalFilters(filtersVar);
    if (!filterSpec.isEmpty()) {
        const int groupCount = static_cast<int>(filterSpec.split(QLatin1Char(';'), Qt::SkipEmptyParts).size());
        const int initIdx = resolveInitialFilterIndex(filtersVar, options.value(QStringLiteral("current_filter")), groupCount);
        args.append(QStringLiteral("--filters"));
        args.append(filterSpec);
        if (initIdx > 0) {
            args.append(QStringLiteral("--filter-index"));
            args.append(QString::number(initIdx));
        }
    }

    args.append(QStringLiteral("--result-file"));
    args.append(resultFile);

    if (!initialFolder.isEmpty() && QFileInfo::exists(initialFolder)) {
        args.append(QStringLiteral("--"));
        args.append(QDir::cleanPath(initialFolder));
    }

    const QString objPath = handle.path();
    auto* req = new PortalRequestObject(this, objPath, msg, resultFile);
    req->setSaveFilesTarget(saveFileNames);
    if (!objPath.isEmpty() && objPath.startsWith(QLatin1Char('/'))) {
        if (QDBusConnection::sessionBus().registerObject(objPath, req)) {
            m_requests.insert(objPath, req);
            m_idleTimer.stop();
        }
    }

    auto* proc = new QProcess(req);
    req->attachProcess(proc);

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), req,
        [req](int exitCode, QProcess::ExitStatus exitStatus) {
            QStringList selectedPaths;
            QFile f(req->resultFile());
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                while (!f.atEnd()) {
                    const QString line = QString::fromUtf8(f.readLine()).trimmed();
                    if (!line.isEmpty())
                        selectedPaths.append(QDir::cleanPath(line));
                }
                f.close();
            }

            if (exitStatus != QProcess::NormalExit || exitCode != 0 || selectedPaths.isEmpty()) {
                req->finish(1u, {});
                return;
            }

            QStringList uris;
            if (!req->saveFileNames().isEmpty()) {
                const QDir dir(selectedPaths.first());
                for (const QString& fname : req->saveFileNames()) {
                    const QUrl u = QUrl::fromLocalFile(dir.filePath(fname));
                    uris.append(QString::fromUtf8(u.toEncoded()));
                }
            } else {
                uris.reserve(selectedPaths.size());
                for (const QString& p : selectedPaths) {
                    const QUrl u = QUrl::fromLocalFile(p);
                    uris.append(QString::fromUtf8(u.toEncoded()));
                }
            }

            QVariantMap results;
            results.insert(QStringLiteral("uris"), uris);
            req->finish(0u, results);
        });

    connect(proc, &QProcess::errorOccurred, req, [req](QProcess::ProcessError) {
        req->finish(1u, {});
    });

    proc->start(QCoreApplication::applicationFilePath(), args);
    return 0u;
}

void PortalService::onRequestDestroyed(const QString& objectPath) {
    m_requests.remove(objectPath);
    if (m_requests.isEmpty())
        m_idleTimer.start();
}

} // namespace nest::core
