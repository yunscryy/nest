#include "windowlaunchconfig.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qjsonarray.h>
#include <quuid.h>

#include <algorithm>

namespace nest::core {

WindowLaunchConfig::WindowLaunchConfig(QObject* parent)
    : QObject(parent)
    , m_windowInstanceId(QStringLiteral("%1-%2")
          .arg(QCoreApplication::applicationPid())
          .arg(QUuid::createUuid().toString(QUuid::Id128).left(8))) {}

void WindowLaunchConfig::setWindowRole(const QString& role) {
    QString norm = QStringLiteral("explorer");
    if (role == QLatin1String("media") || role == QLatin1String("picker") || role == QLatin1String("plugin"))
        norm = role;
    if (m_windowRole == norm)
        return;
    m_windowRole = norm;
    emit windowRoleChanged();
}

void WindowLaunchConfig::setWindowSubRole(const QString& subRole) {
    if (m_windowSubRole == subRole)
        return;
    m_windowSubRole = subRole;
    emit windowRoleChanged();
}

void WindowLaunchConfig::completePicker(const QStringList& paths) {
    if (m_pickerCompleted)
        return;
    m_pickerCompleted = true;

    QStringList clean;
    clean.reserve(paths.size());
    for (const QString& p : paths) {
        const QString c = QDir::cleanPath(p);
        if (!c.isEmpty())
            clean.append(c);
    }
    if (!m_pickerResultFile.isEmpty()) {
        QFile f(m_pickerResultFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            f.write((clean.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
            f.close();
        }
    }
    emit pickerFinished(0, clean);
}

void WindowLaunchConfig::cancelPicker() {
    if (m_pickerCompleted)
        return;
    m_pickerCompleted = true;
    emit pickerFinished(1, {});
}

QJsonObject WindowLaunchConfig::toJson() const {
    QJsonObject obj;
    if (!m_startupPaths.isEmpty())
        obj.insert(QStringLiteral("startupPaths"), QJsonArray::fromStringList(m_startupPaths));
    if (!m_startupViewMode.isEmpty())
        obj.insert(QStringLiteral("startupViewMode"), m_startupViewMode);
    if (!m_startupRevealPaths.isEmpty())
        obj.insert(QStringLiteral("startupRevealPaths"), QJsonArray::fromStringList(m_startupRevealPaths));
    if (!m_startupPropertiesPaths.isEmpty())
        obj.insert(QStringLiteral("startupPropertiesPaths"), QJsonArray::fromStringList(m_startupPropertiesPaths));
    if (!m_startupMediaPath.isEmpty())
        obj.insert(QStringLiteral("startupMediaPath"), m_startupMediaPath);
    if (m_startupMediaPosMs > 0)
        obj.insert(QStringLiteral("startupMediaPosMs"), m_startupMediaPosMs);
    if (m_startupMediaMuted)
        obj.insert(QStringLiteral("startupMediaMuted"), true);
    if (!m_startupAudioPath.isEmpty())
        obj.insert(QStringLiteral("startupAudioPath"), m_startupAudioPath);
    if (m_startupAudioStandalone)
        obj.insert(QStringLiteral("startupAudioStandalone"), true);
    if (!m_startupTextPath.isEmpty())
        obj.insert(QStringLiteral("startupTextPath"), m_startupTextPath);
    if (!m_startupTabState.isEmpty())
        obj.insert(QStringLiteral("startupTabState"), QJsonObject::fromVariantMap(m_startupTabState));
    if (!m_startupPluginViewerId.isEmpty())
        obj.insert(QStringLiteral("startupPluginViewerId"), m_startupPluginViewerId);
    if (!m_startupPluginFilePath.isEmpty())
        obj.insert(QStringLiteral("startupPluginFilePath"), m_startupPluginFilePath);
    if (!m_startupPluginPageUri.isEmpty())
        obj.insert(QStringLiteral("startupPluginPageUri"), m_startupPluginPageUri);
    if (m_startupStandalonePlugin)
        obj.insert(QStringLiteral("startupStandalonePlugin"), true);
    if (!m_startupWindowTitle.isEmpty())
        obj.insert(QStringLiteral("startupWindowTitle"), m_startupWindowTitle);
    if (!m_startupWindowIcon.isEmpty())
        obj.insert(QStringLiteral("startupWindowIcon"), m_startupWindowIcon);

    if (!m_pickerMode.isEmpty())
        obj.insert(QStringLiteral("pickerMode"), m_pickerMode);
    if (m_pickerMultiple)
        obj.insert(QStringLiteral("pickerMultiple"), true);
    if (m_pickerDirectory)
        obj.insert(QStringLiteral("pickerDirectory"), true);
    if (m_pickerExtractMode)
        obj.insert(QStringLiteral("pickerExtractMode"), true);
    if (!m_pickerSuggestedName.isEmpty())
        obj.insert(QStringLiteral("pickerSuggestedName"), m_pickerSuggestedName);
    if (!m_pickerTitle.isEmpty())
        obj.insert(QStringLiteral("pickerTitle"), m_pickerTitle);
    if (!m_pickerAcceptLabel.isEmpty())
        obj.insert(QStringLiteral("pickerAcceptLabel"), m_pickerAcceptLabel);
    if (!m_pickerFilters.isEmpty())
        obj.insert(QStringLiteral("pickerFilters"), QJsonArray::fromVariantList(m_pickerFilters));
    if (m_pickerInitialFilterIndex > 0)
        obj.insert(QStringLiteral("pickerInitialFilterIndex"), m_pickerInitialFilterIndex);
    if (!m_pickerParentWindow.isEmpty())
        obj.insert(QStringLiteral("pickerParentWindow"), m_pickerParentWindow);
    if (!m_pickerResultFile.isEmpty())
        obj.insert(QStringLiteral("pickerResultFile"), m_pickerResultFile);
    if (!m_windowRole.isEmpty())
        obj.insert(QStringLiteral("windowRole"), m_windowRole);
    if (!m_windowSubRole.isEmpty())
        obj.insert(QStringLiteral("windowSubRole"), m_windowSubRole);
    return obj;
}

WindowLaunchConfig* WindowLaunchConfig::fromJson(const QJsonObject& obj, QObject* parent) {
    auto* cfg = new WindowLaunchConfig(parent);
    const auto readStrList = [&](const char* key) {
        QStringList out;
        const QJsonArray arr = obj.value(QLatin1String(key)).toArray();
        out.reserve(arr.size());
        for (const QJsonValue& v : arr) {
            const QString s = v.toString();
            if (!s.isEmpty())
                out.append(s);
        }
        return out;
    };

    cfg->m_startupPaths = readStrList("startupPaths");
    cfg->m_startupViewMode = obj.value(QLatin1String("startupViewMode")).toString();
    cfg->m_startupRevealPaths = readStrList("startupRevealPaths");
    cfg->m_startupPropertiesPaths = readStrList("startupPropertiesPaths");
    cfg->m_startupMediaPath = obj.value(QLatin1String("startupMediaPath")).toString();
    cfg->m_startupMediaPosMs = std::max(0, obj.value(QLatin1String("startupMediaPosMs")).toInt(0));
    cfg->m_startupMediaMuted = obj.value(QLatin1String("startupMediaMuted")).toBool(false);
    cfg->m_startupAudioPath = obj.value(QLatin1String("startupAudioPath")).toString();
    cfg->m_startupAudioStandalone = obj.value(QLatin1String("startupAudioStandalone")).toBool(false);
    cfg->m_startupTextPath = obj.value(QLatin1String("startupTextPath")).toString();
    cfg->m_startupTabState = obj.value(QLatin1String("startupTabState")).toObject().toVariantMap();
    cfg->m_startupPluginViewerId = obj.value(QLatin1String("startupPluginViewerId")).toString();
    cfg->m_startupPluginFilePath = obj.value(QLatin1String("startupPluginFilePath")).toString();
    cfg->m_startupPluginPageUri = obj.value(QLatin1String("startupPluginPageUri")).toString();
    cfg->m_startupStandalonePlugin = obj.value(QLatin1String("startupStandalonePlugin")).toBool(false);
    cfg->m_startupWindowTitle = obj.value(QLatin1String("startupWindowTitle")).toString();
    cfg->m_startupWindowIcon = obj.value(QLatin1String("startupWindowIcon")).toString();

    cfg->m_pickerMode = obj.value(QLatin1String("pickerMode")).toString();
    cfg->m_pickerMultiple = obj.value(QLatin1String("pickerMultiple")).toBool(false);
    cfg->m_pickerDirectory = obj.value(QLatin1String("pickerDirectory")).toBool(false);
    cfg->m_pickerExtractMode = obj.value(QLatin1String("pickerExtractMode")).toBool(false);
    cfg->m_pickerSuggestedName = obj.value(QLatin1String("pickerSuggestedName")).toString();
    cfg->m_pickerTitle = obj.value(QLatin1String("pickerTitle")).toString();
    cfg->m_pickerAcceptLabel = obj.value(QLatin1String("pickerAcceptLabel")).toString();
    cfg->m_pickerFilters = obj.value(QLatin1String("pickerFilters")).toArray().toVariantList();
    cfg->m_pickerInitialFilterIndex = std::max(0, obj.value(QLatin1String("pickerInitialFilterIndex")).toInt(0));
    cfg->m_pickerParentWindow = obj.value(QLatin1String("pickerParentWindow")).toString();
    cfg->m_pickerResultFile = obj.value(QLatin1String("pickerResultFile")).toString();

    const QString role = obj.value(QLatin1String("windowRole")).toString();
    if (!role.isEmpty())
        cfg->setWindowRole(role);
    else if (!cfg->m_pickerMode.isEmpty())
        cfg->setWindowRole(QStringLiteral("picker"));
    else if (cfg->m_startupStandalonePlugin || !cfg->m_startupPluginViewerId.isEmpty())
        cfg->setWindowRole(QStringLiteral("plugin"));
    else if (!cfg->m_startupMediaPath.isEmpty() || !cfg->m_startupTextPath.isEmpty() || cfg->m_startupAudioStandalone)
        cfg->setWindowRole(QStringLiteral("media"));
    else
        cfg->setWindowRole(QStringLiteral("explorer"));

    cfg->m_windowSubRole = obj.value(QLatin1String("windowSubRole")).toString();
    return cfg;
}

} // namespace nest::core
