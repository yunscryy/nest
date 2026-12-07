#include "i18n.hpp"

#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qjsengine.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocale.h>
#include <qqmlengine.h>

#include <algorithm>
#include <cmath>

static void initNestI18nResource() {
    Q_INIT_RESOURCE(nest_i18n);
}

namespace nest::core {

namespace {

enum class PluralCategory { One, Few, Many };

PluralCategory classifyPlural(const QString& lang, int count, const QString& ruleOverride = QString()) {
    const int n = std::abs(count);
    const int mod10 = n % 10;
    const int mod100 = n % 100;

    const QString eff = ruleOverride.isEmpty() ? lang : ruleOverride;

    if (eff == QLatin1String("none"))
        return PluralCategory::Many;

    // East Slavic: Russian, Ukrainian, Belarusian
    if (eff == QLatin1String("east_slavic") ||
        lang == QLatin1String("ru") || lang == QLatin1String("uk") || lang == QLatin1String("be")) {
        if (mod10 == 1 && mod100 != 11)
            return PluralCategory::One;
        if (mod10 >= 2 && mod10 <= 4 && (mod100 < 12 || mod100 > 14))
            return PluralCategory::Few;
        return PluralCategory::Many;
    }

    // Polish
    if (eff == QLatin1String("polish") || lang == QLatin1String("pl")) {
        if (n == 1)
            return PluralCategory::One;
        if (mod10 >= 2 && mod10 <= 4 && (mod100 < 12 || mod100 > 14))
            return PluralCategory::Few;
        return PluralCategory::Many;
    }

    // Czech & Slovak
    if (eff == QLatin1String("czech_slovak") || lang == QLatin1String("cs") || lang == QLatin1String("sk")) {
        if (n == 1)
            return PluralCategory::One;
        if (n >= 2 && n <= 4)
            return PluralCategory::Few;
        return PluralCategory::Many;
    }

    // Romanian
    if (eff == QLatin1String("romanian") || lang == QLatin1String("ro")) {
        if (n == 1)
            return PluralCategory::One;
        if (n == 0 || (mod100 >= 1 && mod100 <= 19))
            return PluralCategory::Few;
        return PluralCategory::Many;
    }

    // French & Brazilian Portuguese treat 0 and 1 as singular, others treat only 1
    if (eff == QLatin1String("french") || lang == QLatin1String("fr") || lang == QLatin1String("pt-br"))
        return (n == 0 || n == 1) ? PluralCategory::One : PluralCategory::Many;

    // Germanic, Finno-Ugric, Turkic & Romance (en, de, es, it, nl, sv, da, fi, nb, hu, tr, kk, id, vi, ...)
    return (n == 1) ? PluralCategory::One : PluralCategory::Many;
}

} // namespace

QString I18n::matchCatalogCode(const QString& rawTag, const QStringList& available) {
    QString tag = rawTag.trimmed().toLower();
    if (tag.isEmpty() || tag == QLatin1String("c") || tag == QLatin1String("posix"))
        return {};
    const int atPos = tag.indexOf(QLatin1Char('@'));
    if (atPos >= 0)
        tag = tag.left(atPos);
    const int dotPos = tag.indexOf(QLatin1Char('.'));
    if (dotPos >= 0)
        tag = tag.left(dotPos);
    tag.replace(QLatin1Char('_'), QLatin1Char('-'));

    if (available.contains(tag))
        return tag;

    // Special regional mappings (Portuguese & Norwegian)
    if (tag == QLatin1String("pt") || tag.startsWith(QLatin1String("pt-"))) {
        if (available.contains(QStringLiteral("pt-br")))
            return QStringLiteral("pt-br");
    }
    if (tag == QLatin1String("no") || tag.startsWith(QLatin1String("no-")) || tag == QLatin1String("nn") ||
        tag.startsWith(QLatin1String("nn-"))) {
        if (available.contains(QStringLiteral("nb")))
            return QStringLiteral("nb");
    }

    const int dashPos = tag.indexOf(QLatin1Char('-'));
    if (dashPos > 0) {
        const QString base = tag.left(dashPos);
        if (available.contains(base))
            return base;
    }
    return {};
}

I18n::I18n(QObject* parent)
    : QObject(parent) {
    initNestI18nResource();
    loadCatalogs();
    m_language = detectSystemLanguage(m_availableLanguages);
    ensureCatalogLoaded(QStringLiteral("en"));
    ensureCatalogLoaded(m_language);
}

void I18n::loadCatalogs() {
    m_catalogs.clear();
    m_builtinLanguages.clear();

    const QDir dir(QStringLiteral(":/i18n"));
    const QFileInfoList files = dir.entryInfoList(QStringList{ QStringLiteral("*.json") }, QDir::Files);
    for (const QFileInfo& fi : files) {
        const QString code = fi.completeBaseName().trimmed().toLower();
        if (code.isEmpty())
            continue;
        m_builtinLanguages.append(code);
    }
    rebuildAvailableLanguages();
}

void I18n::rebuildAvailableLanguages() {
    m_availableLanguages = m_builtinLanguages;
    for (auto it = m_externalLanguages.constBegin(); it != m_externalLanguages.constEnd(); ++it) {
        if (!m_availableLanguages.contains(it.key()))
            m_availableLanguages.append(it.key());
    }

    std::sort(m_availableLanguages.begin(), m_availableLanguages.end(), [](const QString& a, const QString& b) {
        if (a == QLatin1String("en"))
            return true;
        if (b == QLatin1String("en"))
            return false;
        if (a == QLatin1String("ru"))
            return true;
        if (b == QLatin1String("ru"))
            return false;
        return a < b;
    });
}

void I18n::ensureCatalogLoaded(const QString& code) const {
    if (code.isEmpty() || m_catalogs.contains(code))
        return;

    QHash<QString, QString> table;
    auto mergeJsonFile = [&table](const QString& filePath) {
        QFile f(filePath);
        if (!f.open(QIODevice::ReadOnly))
            return;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject())
            return;
        const QJsonObject obj = doc.object();
        table.reserve(table.size() + obj.size());
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            if (it.value().isString())
                table.insert(it.key(), it.value().toString());
        }
    };

    mergeJsonFile(QStringLiteral(":/i18n/") + code + QStringLiteral(".json"));

    const auto extIt = m_externalLanguages.constFind(code);
    if (extIt != m_externalLanguages.constEnd()) {
        for (const QString& fp : extIt->filePaths)
            mergeJsonFile(fp);
        if (!extIt->name.isEmpty() && !table.contains(QStringLiteral("_name")))
            table.insert(QStringLiteral("_name"), extIt->name);
    }

    if (!table.isEmpty())
        m_catalogs.insert(code, std::move(table));
}

void I18n::registerExternalLanguage(const QString& code, const QString& name, const QString& jsonFilePath,
    const QString& pluralRule) {
    const QString norm = code.trimmed().toLower();
    if (norm.isEmpty() || jsonFilePath.isEmpty() || !QFileInfo::exists(jsonFilePath))
        return;

    ExternalLanguageDef def = m_externalLanguages.value(norm);
    def.code = norm;
    if (!name.trimmed().isEmpty())
        def.name = name.trimmed();
    if (!def.filePaths.contains(jsonFilePath))
        def.filePaths.append(jsonFilePath);
    if (!pluralRule.trimmed().isEmpty())
        def.pluralRule = pluralRule.trimmed().toLower();
    m_externalLanguages.insert(norm, def);

    m_catalogs.remove(norm);
    rebuildAvailableLanguages();
    emit catalogsChanged();

    if (m_requestedLanguageMode == norm && m_languageMode != norm) {
        setLanguageMode(norm);
    } else if (m_language == norm) {
        ensureCatalogLoaded(norm);
        emit languageChanged();
    }
}

void I18n::clearExternalLanguages() {
    if (m_externalLanguages.isEmpty())
        return;
    const QStringList extCodes = m_externalLanguages.keys();
    m_externalLanguages.clear();
    for (const QString& c : extCodes)
        m_catalogs.remove(c);
    rebuildAvailableLanguages();
    emit catalogsChanged();

    if (!m_availableLanguages.contains(m_language)) {
        m_languageMode = QStringLiteral("system");
        m_language = detectSystemLanguage(m_availableLanguages);
        ensureCatalogLoaded(m_language);
        emit languageChanged();
    } else if (extCodes.contains(m_language)) {
        ensureCatalogLoaded(m_language);
        emit languageChanged();
    }
}

QVariantList I18n::languageEntries() const {
    QVariantList list;
    list.reserve(m_availableLanguages.size());
    for (const QString& code : m_availableLanguages) {
        ensureCatalogLoaded(code);
        QString name = m_catalogs.value(code).value(QStringLiteral("_name"));
        if (name.isEmpty())
            name = m_externalLanguages.value(code).name;
        if (name.isEmpty())
            name = code.toUpper();
        list.append(QVariantMap{
            { QStringLiteral("code"), code },
            { QStringLiteral("name"), name },
        });
    }
    return list;
}

QString I18n::systemLanguageLabel() const {
    const QString sysLang = detectSystemLanguage(m_availableLanguages);
    ensureCatalogLoaded(sysLang);
    const QString label = m_catalogs.value(sysLang).value(QStringLiteral("settings_lang_system"));
    if (!label.isEmpty())
        return label;
    ensureCatalogLoaded(QStringLiteral("en"));
    const QString fallback = m_catalogs.value(QStringLiteral("en")).value(QStringLiteral("settings_lang_system"));
    return fallback.isEmpty() ? QStringLiteral("System") : fallback;
}

void I18n::setLanguageMode(const QString& mode) {
    const QString cleaned = mode.trimmed().toLower();
    m_requestedLanguageMode = cleaned.isEmpty() ? QStringLiteral("system") : cleaned;
    const QString norm = (cleaned != QLatin1String("system") && m_availableLanguages.contains(cleaned))
                             ? cleaned
                             : QStringLiteral("system");
    const QString nextLang = (norm == QLatin1String("system"))
                                 ? detectSystemLanguage(m_availableLanguages)
                                 : norm;
    ensureCatalogLoaded(nextLang);
    for (auto it = m_catalogs.begin(); it != m_catalogs.end();) {
        if (it.key() != QLatin1String("en") && it.key() != nextLang)
            it = m_catalogs.erase(it);
        else
            ++it;
    }
    if (m_languageMode == norm && m_language == nextLang)
        return;
    m_languageMode = norm;
    m_language = nextLang;
    emit languageChanged();
}

I18n* I18n::instance() {
    static I18n s_instance;
    return &s_instance;
}

I18n* I18n::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    I18n* inst = instance();
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

QString I18n::detectSystemLanguage(const QStringList& available) {
    if (available.isEmpty())
        return QStringLiteral("en");

    QStringList candidates;
    const QString lcAll = qEnvironmentVariable("LC_ALL");
    if (!lcAll.isEmpty())
        candidates.append(lcAll);
    const QString lcMsg = qEnvironmentVariable("LC_MESSAGES");
    if (!lcMsg.isEmpty())
        candidates.append(lcMsg);
    const QString envLanguages = qEnvironmentVariable("LANGUAGE");
    if (!envLanguages.isEmpty())
        candidates.append(envLanguages.split(QLatin1Char(':'), Qt::SkipEmptyParts));
    const QString envLang = qEnvironmentVariable("LANG");
    if (!envLang.isEmpty())
        candidates.append(envLang);

    const QLocale sys = QLocale::system();
    candidates.append(sys.uiLanguages());
    candidates.append(sys.name());
    candidates.append(sys.bcp47Name());

    for (const QString& raw : candidates) {
        const QString matched = matchCatalogCode(raw, available);
        if (!matched.isEmpty())
            return matched;
    }

    if (available.contains(QStringLiteral("en")))
        return QStringLiteral("en");
    return available.first();
}

QString I18n::tr(const QString& key) const {
    ensureCatalogLoaded(m_language);
    const auto langIt = m_catalogs.constFind(m_language);
    if (langIt != m_catalogs.constEnd()) {
        const auto keyIt = langIt.value().constFind(key);
        if (keyIt != langIt.value().constEnd())
            return keyIt.value();
    }
    ensureCatalogLoaded(QStringLiteral("en"));
    const auto enIt = m_catalogs.constFind(QStringLiteral("en"));
    if (enIt != m_catalogs.constEnd()) {
        const auto keyIt = enIt.value().constFind(key);
        if (keyIt != enIt.value().constEnd())
            return keyIt.value();
    }
    return key;
}

QString I18n::arg1(const QString& key, const QString& a1) const {
    return tr(key).arg(a1);
}

QString I18n::arg2(const QString& key, const QString& a1, const QString& a2) const {
    return tr(key).arg(a1, a2);
}

QString I18n::formatPluralCount(int count, const QString& prefix) const {
    const QString ruleOverride = m_externalLanguages.value(m_language).pluralRule;
    const PluralCategory cat = classifyPlural(m_language, count, ruleOverride);
    QString suffix;
    if (cat == PluralCategory::One)
        suffix = QStringLiteral("_one");
    else if (cat == PluralCategory::Few)
        suffix = QStringLiteral("_few");
    else
        suffix = QStringLiteral("_many");
    return tr(prefix + suffix).arg(count);
}

QString I18n::pluralItems(int count) const {
    return formatPluralCount(count, QStringLiteral("plural_item"));
}

QString I18n::pluralFolders(int count) const {
    return formatPluralCount(count, QStringLiteral("plural_folder"));
}

QString I18n::pluralFiles(int count) const {
    return formatPluralCount(count, QStringLiteral("plural_file"));
}

QString I18n::selectedSummary(int count, const QString& sizeStr) const {
    const QString countStr = pluralItems(count);
    if (sizeStr.isEmpty())
        return arg1(QStringLiteral("selected_summary"), countStr);
    return arg2(QStringLiteral("selected_summary_size"), countStr, sizeStr);
}

} // namespace nest::core
