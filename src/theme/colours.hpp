#pragma once

#include <qcolor.h>
#include <qdbusextratypes.h>
#include <qfilesystemwatcher.h>
#include <qfuturewatcher.h>
#include <qhash.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariant.h>

class QQmlEngine;
class QJSEngine;

namespace nest::theme {

struct CustomPaletteDef {
    QString id;       // "plugin:<pluginId>:<paletteId>"
    QString pluginId;
    QString name;
    bool accentAware = false;
    QHash<QString, QColor> lightRoles;
    QHash<QString, QColor> darkRoles;
};

class M3Palette : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

#define M3_PROP(name) Q_PROPERTY(QColor name READ name WRITE set_##name NOTIFY colorsChanged)

    M3_PROP(m3primary_paletteKeyColor)
    M3_PROP(m3secondary_paletteKeyColor)
    M3_PROP(m3tertiary_paletteKeyColor)
    M3_PROP(m3neutral_paletteKeyColor)
    M3_PROP(m3neutral_variant_paletteKeyColor)
    M3_PROP(m3background)
    M3_PROP(m3onBackground)
    M3_PROP(m3surface)
    M3_PROP(m3surfaceDim)
    M3_PROP(m3surfaceBright)
    M3_PROP(m3surfaceContainerLowest)
    M3_PROP(m3surfaceContainerLow)
    M3_PROP(m3surfaceContainer)
    M3_PROP(m3surfaceContainerHigh)
    M3_PROP(m3surfaceContainerHighest)
    M3_PROP(m3onSurface)
    M3_PROP(m3surfaceVariant)
    M3_PROP(m3onSurfaceVariant)
    M3_PROP(m3inverseSurface)
    M3_PROP(m3inverseOnSurface)
    M3_PROP(m3outline)
    M3_PROP(m3outlineVariant)
    M3_PROP(m3shadow)
    M3_PROP(m3scrim)
    M3_PROP(m3surfaceTint)
    M3_PROP(m3primary)
    M3_PROP(m3onPrimary)
    M3_PROP(m3primaryContainer)
    M3_PROP(m3onPrimaryContainer)
    M3_PROP(m3inversePrimary)
    M3_PROP(m3secondary)
    M3_PROP(m3onSecondary)
    M3_PROP(m3secondaryContainer)
    M3_PROP(m3onSecondaryContainer)
    M3_PROP(m3tertiary)
    M3_PROP(m3onTertiary)
    M3_PROP(m3tertiaryContainer)
    M3_PROP(m3onTertiaryContainer)
    M3_PROP(m3error)
    M3_PROP(m3onError)
    M3_PROP(m3errorContainer)
    M3_PROP(m3onErrorContainer)
    M3_PROP(m3success)
    M3_PROP(m3onSuccess)
    M3_PROP(m3successContainer)
    M3_PROP(m3onSuccessContainer)
    M3_PROP(m3primaryFixed)
    M3_PROP(m3primaryFixedDim)
    M3_PROP(m3onPrimaryFixed)
    M3_PROP(m3onPrimaryFixedVariant)
    M3_PROP(m3secondaryFixed)
    M3_PROP(m3secondaryFixedDim)
    M3_PROP(m3onSecondaryFixed)
    M3_PROP(m3onSecondaryFixedVariant)
    M3_PROP(m3tertiaryFixed)
    M3_PROP(m3tertiaryFixedDim)
    M3_PROP(m3onTertiaryFixed)
    M3_PROP(m3onTertiaryFixedVariant)

#undef M3_PROP

public:
    explicit M3Palette(QObject* parent = nullptr)
        : QObject(parent) {}

    void notifyAllChanged() { emit colorsChanged(); }

#define M3_ACCESSOR(name)                                                                                              \
    [[nodiscard]] QColor name() const { return m_##name; }                                                             \
    void set_##name(const QColor& c) { m_##name = c; }

    M3_ACCESSOR(m3primary_paletteKeyColor)
    M3_ACCESSOR(m3secondary_paletteKeyColor)
    M3_ACCESSOR(m3tertiary_paletteKeyColor)
    M3_ACCESSOR(m3neutral_paletteKeyColor)
    M3_ACCESSOR(m3neutral_variant_paletteKeyColor)
    M3_ACCESSOR(m3background)
    M3_ACCESSOR(m3onBackground)
    M3_ACCESSOR(m3surface)
    M3_ACCESSOR(m3surfaceDim)
    M3_ACCESSOR(m3surfaceBright)
    M3_ACCESSOR(m3surfaceContainerLowest)
    M3_ACCESSOR(m3surfaceContainerLow)
    M3_ACCESSOR(m3surfaceContainer)
    M3_ACCESSOR(m3surfaceContainerHigh)
    M3_ACCESSOR(m3surfaceContainerHighest)
    M3_ACCESSOR(m3onSurface)
    M3_ACCESSOR(m3surfaceVariant)
    M3_ACCESSOR(m3onSurfaceVariant)
    M3_ACCESSOR(m3inverseSurface)
    M3_ACCESSOR(m3inverseOnSurface)
    M3_ACCESSOR(m3outline)
    M3_ACCESSOR(m3outlineVariant)
    M3_ACCESSOR(m3shadow)
    M3_ACCESSOR(m3scrim)
    M3_ACCESSOR(m3surfaceTint)
    M3_ACCESSOR(m3primary)
    M3_ACCESSOR(m3onPrimary)
    M3_ACCESSOR(m3primaryContainer)
    M3_ACCESSOR(m3onPrimaryContainer)
    M3_ACCESSOR(m3inversePrimary)
    M3_ACCESSOR(m3secondary)
    M3_ACCESSOR(m3onSecondary)
    M3_ACCESSOR(m3secondaryContainer)
    M3_ACCESSOR(m3onSecondaryContainer)
    M3_ACCESSOR(m3tertiary)
    M3_ACCESSOR(m3onTertiary)
    M3_ACCESSOR(m3tertiaryContainer)
    M3_ACCESSOR(m3onTertiaryContainer)
    M3_ACCESSOR(m3error)
    M3_ACCESSOR(m3onError)
    M3_ACCESSOR(m3errorContainer)
    M3_ACCESSOR(m3onErrorContainer)
    M3_ACCESSOR(m3success)
    M3_ACCESSOR(m3onSuccess)
    M3_ACCESSOR(m3successContainer)
    M3_ACCESSOR(m3onSuccessContainer)
    M3_ACCESSOR(m3primaryFixed)
    M3_ACCESSOR(m3primaryFixedDim)
    M3_ACCESSOR(m3onPrimaryFixed)
    M3_ACCESSOR(m3onPrimaryFixedVariant)
    M3_ACCESSOR(m3secondaryFixed)
    M3_ACCESSOR(m3secondaryFixedDim)
    M3_ACCESSOR(m3onSecondaryFixed)
    M3_ACCESSOR(m3onSecondaryFixedVariant)
    M3_ACCESSOR(m3tertiaryFixed)
    M3_ACCESSOR(m3tertiaryFixedDim)
    M3_ACCESSOR(m3onTertiaryFixed)
    M3_ACCESSOR(m3onTertiaryFixedVariant)

#undef M3_ACCESSOR

signals:
    void colorsChanged();

private:
#define M3_FIELD(name) QColor m_##name;
    M3_FIELD(m3primary_paletteKeyColor)
    M3_FIELD(m3secondary_paletteKeyColor)
    M3_FIELD(m3tertiary_paletteKeyColor)
    M3_FIELD(m3neutral_paletteKeyColor)
    M3_FIELD(m3neutral_variant_paletteKeyColor)
    M3_FIELD(m3background)
    M3_FIELD(m3onBackground)
    M3_FIELD(m3surface)
    M3_FIELD(m3surfaceDim)
    M3_FIELD(m3surfaceBright)
    M3_FIELD(m3surfaceContainerLowest)
    M3_FIELD(m3surfaceContainerLow)
    M3_FIELD(m3surfaceContainer)
    M3_FIELD(m3surfaceContainerHigh)
    M3_FIELD(m3surfaceContainerHighest)
    M3_FIELD(m3onSurface)
    M3_FIELD(m3surfaceVariant)
    M3_FIELD(m3onSurfaceVariant)
    M3_FIELD(m3inverseSurface)
    M3_FIELD(m3inverseOnSurface)
    M3_FIELD(m3outline)
    M3_FIELD(m3outlineVariant)
    M3_FIELD(m3shadow)
    M3_FIELD(m3scrim)
    M3_FIELD(m3surfaceTint)
    M3_FIELD(m3primary)
    M3_FIELD(m3onPrimary)
    M3_FIELD(m3primaryContainer)
    M3_FIELD(m3onPrimaryContainer)
    M3_FIELD(m3inversePrimary)
    M3_FIELD(m3secondary)
    M3_FIELD(m3onSecondary)
    M3_FIELD(m3secondaryContainer)
    M3_FIELD(m3onSecondaryContainer)
    M3_FIELD(m3tertiary)
    M3_FIELD(m3onTertiary)
    M3_FIELD(m3tertiaryContainer)
    M3_FIELD(m3onTertiaryContainer)
    M3_FIELD(m3error)
    M3_FIELD(m3onError)
    M3_FIELD(m3errorContainer)
    M3_FIELD(m3onErrorContainer)
    M3_FIELD(m3success)
    M3_FIELD(m3onSuccess)
    M3_FIELD(m3successContainer)
    M3_FIELD(m3onSuccessContainer)
    M3_FIELD(m3primaryFixed)
    M3_FIELD(m3primaryFixedDim)
    M3_FIELD(m3onPrimaryFixed)
    M3_FIELD(m3onPrimaryFixedVariant)
    M3_FIELD(m3secondaryFixed)
    M3_FIELD(m3secondaryFixedDim)
    M3_FIELD(m3onSecondaryFixed)
    M3_FIELD(m3onSecondaryFixedVariant)
    M3_FIELD(m3tertiaryFixed)
    M3_FIELD(m3tertiaryFixedDim)
    M3_FIELD(m3onTertiaryFixed)
    M3_FIELD(m3onTertiaryFixedVariant)
#undef M3_FIELD
};

class Colours : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool light READ light NOTIFY lightChanged)
    Q_PROPERTY(bool caelestiaActive READ caelestiaActive NOTIFY schemeReloaded)
    Q_PROPERTY(bool caelestiaDetected READ caelestiaDetected NOTIFY schemeReloaded)
    Q_PROPERTY(bool systemAccentAvailable READ systemAccentAvailable NOTIFY schemeReloaded)
    Q_PROPERTY(qreal wallLuminance READ wallLuminance NOTIFY wallLuminanceChanged)
    Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)
    Q_PROPERTY(QString themeVariant READ themeVariant WRITE setThemeVariant NOTIFY themeVariantChanged)
    Q_PROPERTY(QString appColorMode READ appColorMode WRITE setAppColorMode NOTIFY appColorChanged)
    Q_PROPERTY(QString customAccentHex READ customAccentHex WRITE setCustomAccentHex NOTIFY appColorChanged)
    Q_PROPERTY(QVariantList availablePalettes READ availablePalettes NOTIFY palettesChanged)
    Q_PROPERTY(bool currentPaletteUsesAccent READ currentPaletteUsesAccent NOTIFY schemeReloaded)
    Q_PROPERTY(nest::theme::M3Palette* palette READ palette CONSTANT FINAL)
    Q_PROPERTY(nest::theme::M3Palette* tPalette READ tPalette CONSTANT FINAL)

public:
    static Colours* instance();
    static Colours* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] bool light() const { return m_light; }
    [[nodiscard]] bool caelestiaActive() const { return m_caelestiaActive; }
    [[nodiscard]] bool caelestiaDetected() const { return m_caelestiaDetected; }
    [[nodiscard]] bool systemAccentAvailable() const { return m_systemAccentAvailable; }
    [[nodiscard]] qreal wallLuminance() const { return m_wallLuminance; }
    [[nodiscard]] QString themeMode() const { return m_themeMode; }
    void setThemeMode(const QString& mode);
    [[nodiscard]] QString themeVariant() const { return m_themeVariant; }
    void setThemeVariant(const QString& variant);
    [[nodiscard]] QString appColorMode() const { return m_appColorMode; }
    void setAppColorMode(const QString& mode);
    [[nodiscard]] QString customAccentHex() const { return m_customAccentHex; }
    void setCustomAccentHex(const QString& hex);
    [[nodiscard]] QVariantList availablePalettes() const;
    [[nodiscard]] bool currentPaletteUsesAccent() const;

    void registerCustomPalette(const CustomPaletteDef& def);
    void clearCustomPalettes();

    [[nodiscard]] M3Palette* palette() const { return m_palette; }
    [[nodiscard]] M3Palette* tPalette() const { return m_tPalette; }

    Q_INVOKABLE QColor layer(const QColor& c, int layerIdx = 1) const;
    Q_INVOKABLE QColor on(const QColor& c) const;
    Q_INVOKABLE static qreal clamp(qreal v, qreal lo, qreal hi);

signals:
    void lightChanged();
    void wallLuminanceChanged();
    void schemeReloaded();
    void themeModeChanged();
    void themeVariantChanged();
    void appColorChanged();
    void palettesChanged();

private slots:
    void onPortalSettingChanged(const QString& ns, const QString& key, const QDBusVariant& value);

private:
    explicit Colours(QObject* parent = nullptr);

    void reloadTheme();
    void applyGeneratedM3Palette(const QColor& seedAccent, bool light, const QString& variant, bool hardFlavour = false);
    void applyCustomPalette(const CustomPaletteDef& def, bool light, const QColor& seedAccent);
    bool tryLoadCaelestiaScheme(QColor* outPrimarySeed = nullptr, QString* outMode = nullptr,
        QString* outVariant = nullptr, QString* outFlavour = nullptr, bool applyFull = true);
    QColor readCaelestiaScoreSeed() const;
    static QColor detectDesktopAccentColor();
    void queryPortalAppearance();
    void scheduleWallpaperAnalysis();
    void syncTPalette();
    void syncTPaletteImpl(bool notifyBase);
    void setupWatchers();

    static qreal getLuminance(const QColor& c);
    [[nodiscard]] QColor alterColour(const QColor& c, qreal a, int layerIdx) const;

    bool m_light = false;
    bool m_caelestiaActive = false;
    bool m_caelestiaDetected = false;
    bool m_systemAccentAvailable = false;
    qreal m_wallLuminance = 0.0;
    qreal m_computedWallLuminance = -1.0;
    QString m_themeMode = QStringLiteral("system");
    QString m_themeVariant = QStringLiteral("tonalspot");
    QString m_appColorMode = QStringLiteral("system");
    QString m_customAccentHex = QStringLiteral("#4285f4");
    bool m_hasThemeVariantOverride = false;
    bool m_hasPortalColorScheme = false;
    bool m_portalLight = false;
    QColor m_portalAccent;

    M3Palette* m_palette;
    M3Palette* m_tPalette;
    QList<CustomPaletteDef> m_customPalettes;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
    QFutureWatcher<qreal> m_wallWatcher;
    QString m_caelestiaStateDir;
    QString m_caelestiaSchemeFile;
    QString m_caelestiaWallDir;
    QString m_lastWallPath;
    QString m_lastWallKey;
};

} // namespace nest::theme
