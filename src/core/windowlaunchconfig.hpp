#pragma once

#include <qjsonobject.h>
#include <qobject.h>
#include <qqmlregistration.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qvariant.h>

namespace nest::core {

class WindowLaunchConfig : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by host")

    Q_PROPERTY(QStringList startupPaths READ startupPaths CONSTANT FINAL)
    Q_PROPERTY(QString startupViewMode READ startupViewMode CONSTANT FINAL)
    Q_PROPERTY(QStringList startupRevealPaths READ startupRevealPaths CONSTANT FINAL)
    Q_PROPERTY(QStringList startupPropertiesPaths READ startupPropertiesPaths CONSTANT FINAL)
    Q_PROPERTY(QString startupMediaPath READ startupMediaPath CONSTANT FINAL)
    Q_PROPERTY(int startupMediaPosMs READ startupMediaPosMs CONSTANT FINAL)
    Q_PROPERTY(bool startupMediaMuted READ startupMediaMuted CONSTANT FINAL)
    Q_PROPERTY(QString startupAudioPath READ startupAudioPath CONSTANT FINAL)
    Q_PROPERTY(bool startupAudioStandalone READ startupAudioStandalone CONSTANT FINAL)
    Q_PROPERTY(QString startupTextPath READ startupTextPath CONSTANT FINAL)
    Q_PROPERTY(QVariantMap startupTabState READ startupTabState CONSTANT FINAL)
    Q_PROPERTY(QString startupPluginViewerId READ startupPluginViewerId CONSTANT FINAL)
    Q_PROPERTY(QString startupPluginFilePath READ startupPluginFilePath CONSTANT FINAL)
    Q_PROPERTY(QString startupPluginPageUri READ startupPluginPageUri CONSTANT FINAL)
    Q_PROPERTY(bool startupStandalonePlugin READ startupStandalonePlugin CONSTANT FINAL)
    Q_PROPERTY(QString startupWindowTitle READ startupWindowTitle CONSTANT FINAL)
    Q_PROPERTY(QString startupWindowIcon READ startupWindowIcon CONSTANT FINAL)

    Q_PROPERTY(QString pickerMode READ pickerMode CONSTANT FINAL)
    Q_PROPERTY(bool isPickerMode READ isPickerMode CONSTANT FINAL)
    Q_PROPERTY(bool pickerMultiple READ pickerMultiple CONSTANT FINAL)
    Q_PROPERTY(bool pickerDirectory READ pickerDirectory CONSTANT FINAL)
    Q_PROPERTY(bool pickerExtractMode READ pickerExtractMode CONSTANT FINAL)
    Q_PROPERTY(QString pickerSuggestedName READ pickerSuggestedName CONSTANT FINAL)
    Q_PROPERTY(QString pickerTitle READ pickerTitle CONSTANT FINAL)
    Q_PROPERTY(QString pickerAcceptLabel READ pickerAcceptLabel CONSTANT FINAL)
    Q_PROPERTY(QVariantList pickerFilters READ pickerFilters CONSTANT FINAL)
    Q_PROPERTY(int pickerInitialFilterIndex READ pickerInitialFilterIndex CONSTANT FINAL)

    Q_PROPERTY(QString windowInstanceId READ windowInstanceId CONSTANT FINAL)
    Q_PROPERTY(QString windowRole READ windowRole WRITE setWindowRole NOTIFY windowRoleChanged FINAL)
    Q_PROPERTY(QString windowSubRole READ windowSubRole WRITE setWindowSubRole NOTIFY windowRoleChanged FINAL)

public:
    explicit WindowLaunchConfig(QObject* parent = nullptr);

    [[nodiscard]] QStringList startupPaths() const { return m_startupPaths; }
    [[nodiscard]] QString startupViewMode() const { return m_startupViewMode; }
    [[nodiscard]] QStringList startupRevealPaths() const { return m_startupRevealPaths; }
    [[nodiscard]] QStringList startupPropertiesPaths() const { return m_startupPropertiesPaths; }
    [[nodiscard]] QString startupMediaPath() const { return m_startupMediaPath; }
    [[nodiscard]] int startupMediaPosMs() const { return m_startupMediaPosMs; }
    [[nodiscard]] bool startupMediaMuted() const { return m_startupMediaMuted; }
    [[nodiscard]] QString startupAudioPath() const { return m_startupAudioPath; }
    [[nodiscard]] bool startupAudioStandalone() const { return m_startupAudioStandalone; }
    [[nodiscard]] QString startupTextPath() const { return m_startupTextPath; }
    [[nodiscard]] QVariantMap startupTabState() const { return m_startupTabState; }
    [[nodiscard]] QString startupPluginViewerId() const { return m_startupPluginViewerId; }
    [[nodiscard]] QString startupPluginFilePath() const { return m_startupPluginFilePath; }
    [[nodiscard]] QString startupPluginPageUri() const { return m_startupPluginPageUri; }
    [[nodiscard]] bool startupStandalonePlugin() const { return m_startupStandalonePlugin; }
    [[nodiscard]] QString startupWindowTitle() const { return m_startupWindowTitle; }
    [[nodiscard]] QString startupWindowIcon() const { return m_startupWindowIcon; }

    [[nodiscard]] QString pickerMode() const { return m_pickerMode; }
    [[nodiscard]] bool isPickerMode() const { return !m_pickerMode.isEmpty(); }
    [[nodiscard]] bool pickerMultiple() const { return m_pickerMultiple; }
    [[nodiscard]] bool pickerDirectory() const { return m_pickerDirectory; }
    [[nodiscard]] bool pickerExtractMode() const { return m_pickerExtractMode; }
    [[nodiscard]] QString pickerSuggestedName() const { return m_pickerSuggestedName; }
    [[nodiscard]] QString pickerTitle() const { return m_pickerTitle; }
    [[nodiscard]] QString pickerAcceptLabel() const { return m_pickerAcceptLabel; }
    [[nodiscard]] QVariantList pickerFilters() const { return m_pickerFilters; }
    [[nodiscard]] int pickerInitialFilterIndex() const { return m_pickerInitialFilterIndex; }
    [[nodiscard]] QString pickerParentWindow() const { return m_pickerParentWindow; }
    [[nodiscard]] QString pickerResultFile() const { return m_pickerResultFile; }

    [[nodiscard]] QString windowInstanceId() const { return m_windowInstanceId; }
    [[nodiscard]] QString windowRole() const { return m_windowRole; }
    void setWindowRole(const QString& role);
    [[nodiscard]] QString windowSubRole() const { return m_windowSubRole; }
    void setWindowSubRole(const QString& subRole);

    Q_INVOKABLE void completePicker(const QStringList& paths);
    Q_INVOKABLE void cancelPicker();

    [[nodiscard]] QJsonObject toJson() const;
    static WindowLaunchConfig* fromJson(const QJsonObject& obj, QObject* parent = nullptr);

signals:
    void windowRoleChanged();
    void pickerFinished(int exitCode, const QStringList& paths);

private:
    QStringList m_startupPaths;
    QString m_startupViewMode;
    QStringList m_startupRevealPaths;
    QStringList m_startupPropertiesPaths;
    QString m_startupMediaPath;
    int m_startupMediaPosMs = 0;
    bool m_startupMediaMuted = false;
    QString m_startupAudioPath;
    bool m_startupAudioStandalone = false;
    QString m_startupTextPath;
    QVariantMap m_startupTabState;
    QString m_startupPluginViewerId;
    QString m_startupPluginFilePath;
    QString m_startupPluginPageUri;
    bool m_startupStandalonePlugin = false;
    QString m_startupWindowTitle;
    QString m_startupWindowIcon;

    QString m_pickerMode;
    bool m_pickerMultiple = false;
    bool m_pickerDirectory = false;
    bool m_pickerExtractMode = false;
    QString m_pickerSuggestedName;
    QString m_pickerTitle;
    QString m_pickerAcceptLabel;
    QVariantList m_pickerFilters;
    int m_pickerInitialFilterIndex = 0;
    QString m_pickerParentWindow;
    QString m_pickerResultFile;
    bool m_pickerCompleted = false;

    QString m_windowInstanceId;
    QString m_windowRole = QStringLiteral("explorer");
    QString m_windowSubRole;
};

} // namespace nest::core
