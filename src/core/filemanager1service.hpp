#pragma once

#include <qdbusabstractadaptor.h>
#include <qobject.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qtimer.h>

namespace nest::core {

class FileManager1Service;

class FileManager1Adaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
    Q_CLASSINFO("D-Bus Introspection",
        "  <interface name=\"org.freedesktop.FileManager1\">\n"
        "    <method name=\"ShowFolders\">\n"
        "      <arg direction=\"in\" type=\"as\" name=\"uriList\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"startUpId\"/>\n"
        "    </method>\n"
        "    <method name=\"ShowItems\">\n"
        "      <arg direction=\"in\" type=\"as\" name=\"uriList\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"startUpId\"/>\n"
        "    </method>\n"
        "    <method name=\"ShowItemProperties\">\n"
        "      <arg direction=\"in\" type=\"as\" name=\"uriList\"/>\n"
        "      <arg direction=\"in\" type=\"s\" name=\"startUpId\"/>\n"
        "    </method>\n"
        "    <method name=\"SortOrderForUrl\">\n"
        "      <arg direction=\"in\" type=\"s\" name=\"url\"/>\n"
        "      <arg direction=\"out\" type=\"s\" name=\"role\"/>\n"
        "      <arg direction=\"out\" type=\"s\" name=\"order\"/>\n"
        "    </method>\n"
        "  </interface>\n")

public:
    explicit FileManager1Adaptor(FileManager1Service* service);

public Q_SLOTS:
    void ShowFolders(const QStringList& uriList, const QString& startUpId);
    void ShowItems(const QStringList& uriList, const QString& startUpId);
    void ShowItemProperties(const QStringList& uriList, const QString& startUpId);
    QString SortOrderForUrl(const QString& url, QString& order);

private:
    FileManager1Service* m_service = nullptr;
};

class FileManager1Service : public QObject {
    Q_OBJECT
public:
    explicit FileManager1Service(bool quitOnIdle = false, QObject* parent = nullptr);
    ~FileManager1Service() override;

    bool start();

    void showFolders(const QStringList& uriList, const QString& startUpId);
    void showItems(const QStringList& uriList, const QString& startUpId);
    void showItemProperties(const QStringList& uriList, const QString& startUpId);

private:
    static QStringList normalizeLocalPaths(const QStringList& uriList);
    void bumpIdleTimer();

    bool m_quitOnIdle = false;
    bool m_registered = false;
    QTimer m_idleTimer;
};

} // namespace nest::core
