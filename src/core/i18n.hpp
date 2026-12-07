#pragma once

#include <qhash.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qvariant.h>

class QQmlEngine;
class QJSEngine;

namespace nest::core {

class I18n : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tr)
    QML_SINGLETON

    Q_PROPERTY(QString language READ language NOTIFY languageChanged FINAL)
    Q_PROPERTY(QString languageMode READ languageMode WRITE setLanguageMode NOTIFY languageChanged FINAL)
    Q_PROPERTY(QStringList availableLanguages READ availableLanguages NOTIFY catalogsChanged FINAL)
    Q_PROPERTY(QVariantList languageEntries READ languageEntries NOTIFY catalogsChanged FINAL)
    Q_PROPERTY(QString systemLanguageLabel READ systemLanguageLabel CONSTANT FINAL)
    Q_PROPERTY(bool isRussian READ isRussian NOTIFY languageChanged FINAL)
    Q_PROPERTY(QString empty READ empty NOTIFY languageChanged FINAL)

public:
    static I18n* instance();
    static I18n* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] QString language() const { return m_language; }
    [[nodiscard]] QString languageMode() const { return m_languageMode; }
    [[nodiscard]] QStringList availableLanguages() const { return m_availableLanguages; }
    [[nodiscard]] QVariantList languageEntries() const;
    [[nodiscard]] QString systemLanguageLabel() const;
    void setLanguageMode(const QString& mode);
    [[nodiscard]] bool isRussian() const { return m_language == QLatin1String("ru"); }
    [[nodiscard]] QString empty() const { return {}; }

    void registerExternalLanguage(const QString& code, const QString& name, const QString& jsonFilePath,
        const QString& pluralRule = QStringLiteral("germanic"));
    void clearExternalLanguages();

    static QString matchCatalogCode(const QString& rawTag, const QStringList& available);

    Q_INVOKABLE QString tr(const QString& key) const;
    Q_INVOKABLE QString arg1(const QString& key, const QString& a1) const;
    Q_INVOKABLE QString arg2(const QString& key, const QString& a1, const QString& a2) const;
    Q_INVOKABLE QString pluralItems(int count) const;
    Q_INVOKABLE QString pluralFolders(int count) const;
    Q_INVOKABLE QString pluralFiles(int count) const;
    Q_INVOKABLE QString selectedSummary(int count, const QString& sizeStr) const;

signals:
    void languageChanged();
    void catalogsChanged();

private:
    explicit I18n(QObject* parent = nullptr);

    struct ExternalLanguageDef {
        QString code;
        QString name;
        QStringList filePaths;
        QString pluralRule = QStringLiteral("germanic");
    };

    void loadCatalogs();
    void rebuildAvailableLanguages();
    void ensureCatalogLoaded(const QString& code) const;
    static QString detectSystemLanguage(const QStringList& available);
    QString formatPluralCount(int count, const QString& prefix) const;

    QString m_language;
    QString m_languageMode = QStringLiteral("system");
    QString m_requestedLanguageMode = QStringLiteral("system");
    QStringList m_builtinLanguages;
    QStringList m_availableLanguages;
    QHash<QString, ExternalLanguageDef> m_externalLanguages;
    mutable QHash<QString, QHash<QString, QString>> m_catalogs;
};

} // namespace nest::core
