#pragma once

#include <qdbusabstractadaptor.h>
#include <qdbuscontext.h>
#include <qdbusextratypes.h>
#include <qdbusmessage.h>
#include <qhash.h>
#include <qobject.h>
#include <qprocess.h>
#include <qstring.h>
#include <qtimer.h>
#include <qvariant.h>

namespace nest::core {

class PortalService;

class PortalRequestObject : public QObject {
    Q_OBJECT
public:
    PortalRequestObject(PortalService* service, QString objectPath, QDBusMessage dbusMsg, QString resultFile);
    ~PortalRequestObject() override;

    void attachProcess(QProcess* proc);
    void setSaveFilesTarget(const QStringList& fileNames) { m_saveFileNames = fileNames; }
    [[nodiscard]] const QStringList& saveFileNames() const { return m_saveFileNames; }
    [[nodiscard]] QString resultFile() const { return m_resultFile; }
    [[nodiscard]] QString objectPath() const { return m_objectPath; }

    void finish(uint responseCode, const QVariantMap& results);
    void abortFromRemote();

private:
    PortalService* m_service = nullptr;
    QString m_objectPath;
    QDBusMessage m_dbusMsg;
    QString m_resultFile;
    QStringList m_saveFileNames;
    QProcess* m_process = nullptr;
    bool m_finished = false;
};

class PortalRequestAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.Request")
    Q_CLASSINFO("D-Bus Introspection",
        "  <interface name=\"org.freedesktop.impl.portal.Request\">\n"
        "    <method name=\"Close\"/>\n"
        "  </interface>\n")
public:
    explicit PortalRequestAdaptor(PortalRequestObject* req);

public Q_SLOTS:
    void Close();

private:
    PortalRequestObject* m_req = nullptr;
};

class PortalFileChooserAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
    Q_CLASSINFO("D-Bus Introspection",
        "  <interface name=\"org.freedesktop.impl.portal.FileChooser\">\n"
        "    <property access=\"read\" type=\"u\" name=\"version\"/>\n"
        "    <method name=\"OpenFile\">\n"
        "      <arg direction=\"in\" type=\"o\" name=\"handle\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"app_id\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"parent_window\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"title\"/>\n"
        "      <annotation value=\"QVariantMap\" name=\"org.qtproject.QtDBus.QtTypeName.In4\"/>\n"
        "      <arg direction=\"in\" type=\"a{sv}\" name=\"options\"/>\n"
        "      <arg direction=\"out\" type=\"u\" name=\"response\"/>\n"
        "      <annotation value=\"QVariantMap\" name=\"org.qtproject.QtDBus.QtTypeName.Out1\"/>\n"
        "      <arg direction=\"out\" type=\"a{sv}\" name=\"results\"/>\n"
        "    </method>\n"
        "    <method name=\"SaveFile\">\n"
        "      <arg direction=\"in\" type=\"o\" name=\"handle\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"app_id\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"parent_window\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"title\"/>\n"
        "      <annotation value=\"QVariantMap\" name=\"org.qtproject.QtDBus.QtTypeName.In4\"/>\n"
        "      <arg direction=\"in\" type=\"a{sv}\" name=\"options\"/>\n"
        "      <arg direction=\"out\" type=\"u\" name=\"response\"/>\n"
        "      <annotation value=\"QVariantMap\" name=\"org.qtproject.QtDBus.QtTypeName.Out1\"/>\n"
        "      <arg direction=\"out\" type=\"a{sv}\" name=\"results\"/>\n"
        "    </method>\n"
        "    <method name=\"SaveFiles\">\n"
        "      <arg direction=\"in\" type=\"o\" name=\"handle\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"app_id\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"parent_window\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"title\"/>\n"
        "      <annotation value=\"QVariantMap\" name=\"org.qtproject.QtDBus.QtTypeName.In4\"/>\n"
        "      <arg direction=\"in\" type=\"a{sv}\" name=\"options\"/>\n"
        "      <arg direction=\"out\" type=\"u\" name=\"response\"/>\n"
        "      <annotation value=\"QVariantMap\" name=\"org.qtproject.QtDBus.QtTypeName.Out1\"/>\n"
        "      <arg direction=\"out\" type=\"a{sv}\" name=\"results\"/>\n"
        "    </method>\n"
        "  </interface>\n")

    Q_PROPERTY(uint version READ version CONSTANT)

public:
    explicit PortalFileChooserAdaptor(PortalService* service);

    [[nodiscard]] uint version() const { return 4u; }

public Q_SLOTS:
    uint OpenFile(const QDBusObjectPath& handle, const QString& app_id, const QString& parent_window,
        const QString& title, const QVariantMap& options, QVariantMap& results);
    uint SaveFile(const QDBusObjectPath& handle, const QString& app_id, const QString& parent_window,
        const QString& title, const QVariantMap& options, QVariantMap& results);
    uint SaveFiles(const QDBusObjectPath& handle, const QString& app_id, const QString& parent_window,
        const QString& title, const QVariantMap& options, QVariantMap& results);

private:
    PortalService* m_service = nullptr;
};

class PortalService : public QObject, protected QDBusContext {
    Q_OBJECT
public:
    struct PortalFilterRule {
        quint32 type = 0;
        QString pattern;
    };

    struct PortalFilterGroup {
        QString label;
        QList<PortalFilterRule> rules;
    };

    explicit PortalService(QObject* parent = nullptr);
    ~PortalService() override;

    bool start();

    static QString collapseCaseBrackets(const QString& pattern);
    static void normalizeGlobPattern(const QString& globPattern, QStringList* outExts, bool* outWildcard);
    static QString formatPortalFilterGroups(const QList<PortalFilterGroup>& groups);
    static QString parsePortalFilters(const QVariant& filtersVariant);
    static int resolveInitialFilterIndex(const QVariant& filtersVariant, const QVariant& currentFilterVariant,
        int formattedGroupCount);
    static QString stripMnemonic(const QString& label);
    static QString decodePortalPathBytes(const QVariant& value);

private:
    friend class PortalFileChooserAdaptor;
    friend class PortalRequestObject;

    uint launchDialog(const QString& mode, const QDBusObjectPath& handle, const QString& parentWindow,
        const QString& title, const QVariantMap& options, bool directoryOverride, bool multipleOverride,
        const QStringList& saveFileNames);
    void onRequestDestroyed(const QString& objectPath);

    QHash<QString, PortalRequestObject*> m_requests;
    QTimer m_idleTimer;
    bool m_registered = false;
};

} // namespace nest::core
