#pragma once

#include <qeasingcurve.h>
#include <qfilesystemwatcher.h>
#include <qfont.h>
#include <qobject.h>
#include <qproperty.h>
#include <qqmlintegration.h>
#include <qtimer.h>

#include <limits>

#include "fontbuilder.hpp"

class QQmlEngine;
class QJSEngine;

namespace nest::theme {

class RoundingTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY valuesChanged)
    Q_PROPERTY(int extraSmall READ extraSmall NOTIFY valuesChanged)
    Q_PROPERTY(int small READ small NOTIFY valuesChanged)
    Q_PROPERTY(int medium READ medium NOTIFY valuesChanged)
    Q_PROPERTY(int large READ large NOTIFY valuesChanged)
    Q_PROPERTY(int largeIncreased READ largeIncreased NOTIFY valuesChanged)
    Q_PROPERTY(int extraLarge READ extraLarge NOTIFY valuesChanged)
    Q_PROPERTY(int extraLargeIncreased READ extraLargeIncreased NOTIFY valuesChanged)
    Q_PROPERTY(int extraExtraLarge READ extraExtraLarge NOTIFY valuesChanged)
    Q_PROPERTY(int full READ full CONSTANT)

public:
    explicit RoundingTokens(QObject* parent = nullptr);

    [[nodiscard]] qreal scale() const { return m_scale; }
    void setScale(qreal s);

    [[nodiscard]] int extraSmall() const { return static_cast<int>(4 * m_scale); }
    [[nodiscard]] int small() const { return static_cast<int>(8 * m_scale); }
    [[nodiscard]] int medium() const { return static_cast<int>(12 * m_scale); }
    [[nodiscard]] int large() const { return static_cast<int>(16 * m_scale); }
    [[nodiscard]] int largeIncreased() const { return static_cast<int>(20 * m_scale); }
    [[nodiscard]] int extraLarge() const { return static_cast<int>(28 * m_scale); }
    [[nodiscard]] int extraLargeIncreased() const { return static_cast<int>(32 * m_scale); }
    [[nodiscard]] int extraExtraLarge() const { return static_cast<int>(48 * m_scale); }
    [[nodiscard]] static int full() { return std::numeric_limits<int>::max(); }

signals:
    void valuesChanged();

private:
    qreal m_scale = 1.0;
};

class SpacingTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY valuesChanged)
    Q_PROPERTY(int extraSmall READ extraSmall NOTIFY valuesChanged)
    Q_PROPERTY(int small READ small NOTIFY valuesChanged)
    Q_PROPERTY(int medium READ medium NOTIFY valuesChanged)
    Q_PROPERTY(int large READ large NOTIFY valuesChanged)
    Q_PROPERTY(int largeIncreased READ largeIncreased NOTIFY valuesChanged)
    Q_PROPERTY(int extraLarge READ extraLarge NOTIFY valuesChanged)
    Q_PROPERTY(int extraLargeIncreased READ extraLargeIncreased NOTIFY valuesChanged)
    Q_PROPERTY(int extraExtraLarge READ extraExtraLarge NOTIFY valuesChanged)

public:
    explicit SpacingTokens(QObject* parent = nullptr);

    [[nodiscard]] qreal scale() const { return m_scale; }
    void setScale(qreal s);

    [[nodiscard]] int extraSmall() const { return static_cast<int>(4 * m_scale); }
    [[nodiscard]] int small() const { return static_cast<int>(8 * m_scale); }
    [[nodiscard]] int medium() const { return static_cast<int>(12 * m_scale); }
    [[nodiscard]] int large() const { return static_cast<int>(16 * m_scale); }
    [[nodiscard]] int largeIncreased() const { return static_cast<int>(20 * m_scale); }
    [[nodiscard]] int extraLarge() const { return static_cast<int>(28 * m_scale); }
    [[nodiscard]] int extraLargeIncreased() const { return static_cast<int>(32 * m_scale); }
    [[nodiscard]] int extraExtraLarge() const { return static_cast<int>(48 * m_scale); }

signals:
    void valuesChanged();

private:
    qreal m_scale = 1.0;
};

class PaddingTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY valuesChanged)
    Q_PROPERTY(int extraSmall READ extraSmall NOTIFY valuesChanged)
    Q_PROPERTY(int small READ small NOTIFY valuesChanged)
    Q_PROPERTY(int medium READ medium NOTIFY valuesChanged)
    Q_PROPERTY(int large READ large NOTIFY valuesChanged)
    Q_PROPERTY(int largeIncreased READ largeIncreased NOTIFY valuesChanged)
    Q_PROPERTY(int extraLarge READ extraLarge NOTIFY valuesChanged)
    Q_PROPERTY(int extraLargeIncreased READ extraLargeIncreased NOTIFY valuesChanged)
    Q_PROPERTY(int extraExtraLarge READ extraExtraLarge NOTIFY valuesChanged)

public:
    explicit PaddingTokens(QObject* parent = nullptr);

    [[nodiscard]] qreal scale() const { return m_scale; }
    void setScale(qreal s);

    [[nodiscard]] int extraSmall() const { return static_cast<int>(4 * m_scale); }
    [[nodiscard]] int small() const { return static_cast<int>(8 * m_scale); }
    [[nodiscard]] int medium() const { return static_cast<int>(12 * m_scale); }
    [[nodiscard]] int large() const { return static_cast<int>(16 * m_scale); }
    [[nodiscard]] int largeIncreased() const { return static_cast<int>(20 * m_scale); }
    [[nodiscard]] int extraLarge() const { return static_cast<int>(28 * m_scale); }
    [[nodiscard]] int extraLargeIncreased() const { return static_cast<int>(32 * m_scale); }
    [[nodiscard]] int extraExtraLarge() const { return static_cast<int>(48 * m_scale); }

signals:
    void valuesChanged();

private:
    qreal m_scale = 1.0;
};

class AnimDurationTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(qreal scale READ scale WRITE setScale NOTIFY valuesChanged)
    Q_PROPERTY(int small READ small NOTIFY valuesChanged)
    Q_PROPERTY(int normal READ normal NOTIFY valuesChanged)
    Q_PROPERTY(int large READ large NOTIFY valuesChanged)
    Q_PROPERTY(int extraLarge READ extraLarge NOTIFY valuesChanged)
    Q_PROPERTY(int expressiveFastSpatial READ expressiveFastSpatial NOTIFY valuesChanged)
    Q_PROPERTY(int expressiveDefaultSpatial READ expressiveDefaultSpatial NOTIFY valuesChanged)
    Q_PROPERTY(int expressiveSlowSpatial READ expressiveSlowSpatial NOTIFY valuesChanged)
    Q_PROPERTY(int expressiveFastEffects READ expressiveFastEffects NOTIFY valuesChanged)
    Q_PROPERTY(int expressiveDefaultEffects READ expressiveDefaultEffects NOTIFY valuesChanged)
    Q_PROPERTY(int expressiveSlowEffects READ expressiveSlowEffects NOTIFY valuesChanged)

public:
    explicit AnimDurationTokens(QObject* parent = nullptr);

    [[nodiscard]] qreal scale() const { return m_scale; }
    void setScale(qreal s);

    [[nodiscard]] int small() const { return static_cast<int>(200 * m_scale); }
    [[nodiscard]] int normal() const { return static_cast<int>(400 * m_scale); }
    [[nodiscard]] int large() const { return static_cast<int>(600 * m_scale); }
    [[nodiscard]] int extraLarge() const { return static_cast<int>(1000 * m_scale); }
    [[nodiscard]] int expressiveFastSpatial() const { return static_cast<int>(350 * m_scale); }
    [[nodiscard]] int expressiveDefaultSpatial() const { return static_cast<int>(500 * m_scale); }
    [[nodiscard]] int expressiveSlowSpatial() const { return static_cast<int>(650 * m_scale); }
    [[nodiscard]] int expressiveFastEffects() const { return static_cast<int>(150 * m_scale); }
    [[nodiscard]] int expressiveDefaultEffects() const { return static_cast<int>(200 * m_scale); }
    [[nodiscard]] int expressiveSlowEffects() const { return static_cast<int>(300 * m_scale); }

signals:
    void valuesChanged();

private:
    qreal m_scale = 1.0;
};

class AnimTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QEasingCurve emphasized READ emphasized CONSTANT)
    Q_PROPERTY(QEasingCurve emphasizedAccel READ emphasizedAccel CONSTANT)
    Q_PROPERTY(QEasingCurve emphasizedDecel READ emphasizedDecel CONSTANT)
    Q_PROPERTY(QEasingCurve standard READ standard CONSTANT)
    Q_PROPERTY(QEasingCurve standardAccel READ standardAccel CONSTANT)
    Q_PROPERTY(QEasingCurve standardDecel READ standardDecel CONSTANT)
    Q_PROPERTY(QEasingCurve expressiveFastSpatial READ expressiveFastSpatial CONSTANT)
    Q_PROPERTY(QEasingCurve expressiveDefaultSpatial READ expressiveDefaultSpatial CONSTANT)
    Q_PROPERTY(QEasingCurve expressiveSlowSpatial READ expressiveSlowSpatial CONSTANT)
    Q_PROPERTY(QEasingCurve expressiveFastEffects READ expressiveFastEffects CONSTANT)
    Q_PROPERTY(QEasingCurve expressiveDefaultEffects READ expressiveDefaultEffects CONSTANT)
    Q_PROPERTY(QEasingCurve expressiveSlowEffects READ expressiveSlowEffects CONSTANT)
    Q_PROPERTY(nest::theme::AnimDurationTokens* durations READ durations CONSTANT)

public:
    explicit AnimTokens(QObject* parent = nullptr);

    [[nodiscard]] QEasingCurve emphasized() const { return m_emphasized; }
    [[nodiscard]] QEasingCurve emphasizedAccel() const { return m_emphasizedAccel; }
    [[nodiscard]] QEasingCurve emphasizedDecel() const { return m_emphasizedDecel; }
    [[nodiscard]] QEasingCurve standard() const { return m_standard; }
    [[nodiscard]] QEasingCurve standardAccel() const { return m_standardAccel; }
    [[nodiscard]] QEasingCurve standardDecel() const { return m_standardDecel; }
    [[nodiscard]] QEasingCurve expressiveFastSpatial() const { return m_expressiveFastSpatial; }
    [[nodiscard]] QEasingCurve expressiveDefaultSpatial() const { return m_expressiveDefaultSpatial; }
    [[nodiscard]] QEasingCurve expressiveSlowSpatial() const { return m_expressiveSlowSpatial; }
    [[nodiscard]] QEasingCurve expressiveFastEffects() const { return m_expressiveFastEffects; }
    [[nodiscard]] QEasingCurve expressiveDefaultEffects() const { return m_expressiveDefaultEffects; }
    [[nodiscard]] QEasingCurve expressiveSlowEffects() const { return m_expressiveSlowEffects; }
    [[nodiscard]] AnimDurationTokens* durations() const { return m_durations; }

private:
    static QEasingCurve buildCurve(const QList<qreal>& points);

    AnimDurationTokens* m_durations;
    QEasingCurve m_emphasized;
    QEasingCurve m_emphasizedAccel;
    QEasingCurve m_emphasizedDecel;
    QEasingCurve m_standard;
    QEasingCurve m_standardAccel;
    QEasingCurve m_standardDecel;
    QEasingCurve m_expressiveFastSpatial;
    QEasingCurve m_expressiveDefaultSpatial;
    QEasingCurve m_expressiveSlowSpatial;
    QEasingCurve m_expressiveFastEffects;
    QEasingCurve m_expressiveDefaultEffects;
    QEasingCurve m_expressiveSlowEffects;
};

class FontStyle;
class IconFontStyle;

class FontBuilders : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(nest::theme::FontBuilder large READ large NOTIFY buildersChanged FINAL)
    Q_PROPERTY(nest::theme::FontBuilder medium READ medium NOTIFY buildersChanged FINAL)
    Q_PROPERTY(nest::theme::FontBuilder small READ small NOTIFY buildersChanged FINAL)

public:
    explicit FontBuilders(const FontStyle* style, QObject* parent = nullptr);

    [[nodiscard]] FontBuilder large() const;
    [[nodiscard]] FontBuilder medium() const;
    [[nodiscard]] FontBuilder small() const;

signals:
    void buildersChanged();

protected:
    const FontStyle* m_style;
};

class IconFontBuilders : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(nest::theme::FontBuilder extraLarge READ extraLarge NOTIFY buildersChanged FINAL)
    Q_PROPERTY(nest::theme::FontBuilder large READ large NOTIFY buildersChanged FINAL)
    Q_PROPERTY(nest::theme::FontBuilder medium READ medium NOTIFY buildersChanged FINAL)
    Q_PROPERTY(nest::theme::FontBuilder small READ small NOTIFY buildersChanged FINAL)

public:
    explicit IconFontBuilders(const IconFontStyle* style, QObject* parent = nullptr);

    [[nodiscard]] FontBuilder extraLarge() const;
    [[nodiscard]] FontBuilder large() const;
    [[nodiscard]] FontBuilder medium() const;
    [[nodiscard]] FontBuilder small() const;

signals:
    void buildersChanged();

private:
    const IconFontStyle* m_style;
};

class FontStyle : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QFont large READ large NOTIFY fontsChanged FINAL)
    Q_PROPERTY(QFont medium READ medium NOTIFY fontsChanged FINAL)
    Q_PROPERTY(QFont small READ small NOTIFY fontsChanged FINAL)
    Q_PROPERTY(nest::theme::FontBuilders* builders READ builders CONSTANT FINAL)

public:
    explicit FontStyle(QObject* parent = nullptr);

    void setFonts(const QFont& large, const QFont& medium, const QFont& small);

    [[nodiscard]] QFont large() const { return m_large; }
    [[nodiscard]] QFont medium() const { return m_medium; }
    [[nodiscard]] QFont small() const { return m_small; }
    [[nodiscard]] FontBuilders* builders() const { return m_builders; }

signals:
    void fontsChanged();

protected:
    QFont m_large;
    QFont m_medium;
    QFont m_small;
    FontBuilders* m_builders;
};

class IconFontStyle : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QFont extraLarge READ extraLarge NOTIFY fontsChanged FINAL)
    Q_PROPERTY(QFont large READ large NOTIFY fontsChanged FINAL)
    Q_PROPERTY(QFont medium READ medium NOTIFY fontsChanged FINAL)
    Q_PROPERTY(QFont small READ small NOTIFY fontsChanged FINAL)
    Q_PROPERTY(QString family READ family CONSTANT FINAL)
    Q_PROPERTY(QString filledFamily READ filledFamily CONSTANT FINAL)
    Q_PROPERTY(nest::theme::IconFontBuilders* builders READ builders CONSTANT FINAL)

public:
    explicit IconFontStyle(QObject* parent = nullptr);

    void setIconFonts(const QFont& extraLarge, const QFont& large, const QFont& medium, const QFont& small);
    void setFamilies(const QString& family, const QString& filledFamily);
    Q_INVOKABLE nest::theme::FontBuilder size(qreal pointSize) const;

    [[nodiscard]] QFont extraLarge() const { return m_extraLarge; }
    [[nodiscard]] QFont large() const { return m_large; }
    [[nodiscard]] QFont medium() const { return m_medium; }
    [[nodiscard]] QFont small() const { return m_small; }
    [[nodiscard]] QString family() const { return m_family; }
    [[nodiscard]] QString filledFamily() const { return m_filledFamily; }
    [[nodiscard]] IconFontBuilders* builders() const { return m_builders; }

signals:
    void fontsChanged();

private:
    QFont m_extraLarge;
    QFont m_large;
    QFont m_medium;
    QFont m_small;
    QString m_family;
    QString m_filledFamily;
    IconFontBuilders* m_builders;
};

class FontTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(nest::theme::FontStyle* headline READ headline CONSTANT FINAL)
    Q_PROPERTY(nest::theme::FontStyle* title READ title CONSTANT FINAL)
    Q_PROPERTY(nest::theme::FontStyle* body READ body CONSTANT FINAL)
    Q_PROPERTY(nest::theme::FontStyle* label READ label CONSTANT FINAL)
    Q_PROPERTY(nest::theme::FontStyle* mono READ mono CONSTANT FINAL)
    Q_PROPERTY(nest::theme::IconFontStyle* icon READ icon CONSTANT FINAL)

public:
    explicit FontTokens(QObject* parent = nullptr);

    void setScale(qreal scale);
    void setStyle(const QString& style);
    [[nodiscard]] QString style() const { return m_style; }
    [[nodiscard]] QString sansFamily() const { return m_sansFamily; }
    Q_INVOKABLE QFont badge(qreal pixelSize, int weight = 700) const;

    [[nodiscard]] FontStyle* headline() const { return m_headline; }
    [[nodiscard]] FontStyle* title() const { return m_title; }
    [[nodiscard]] FontStyle* body() const { return m_body; }
    [[nodiscard]] FontStyle* label() const { return m_label; }
    [[nodiscard]] FontStyle* mono() const { return m_mono; }
    [[nodiscard]] IconFontStyle* icon() const { return m_icon; }

private:
    static QFont makeFont(const QStringList& families, qreal pointSize, float weight, float rond = -1.0f);
    void applyScale();

    QStringList m_sansFamilies;
    QString m_sansFamily;
    QString m_monoFamily;
    QString m_iconFamily;
    QString m_style = QStringLiteral("default");
    qreal m_scale = 1.0;

    FontStyle* m_headline;
    FontStyle* m_title;
    FontStyle* m_body;
    FontStyle* m_label;
    FontStyle* m_mono;
    IconFontStyle* m_icon;
};

class TransparencyTokens : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(qreal base READ base WRITE setBase NOTIFY changed)
    Q_PROPERTY(qreal layers READ layers WRITE setLayers NOTIFY changed)

public:
    explicit TransparencyTokens(QObject* parent = nullptr);

    [[nodiscard]] bool enabled() const { return m_enabled; }
    void setEnabled(bool v);
    void setUserOverride(bool enabled);
    void clearUserOverride();

    [[nodiscard]] qreal base() const { return m_base; }
    void setBase(qreal v);

    [[nodiscard]] qreal layers() const { return m_layers; }
    void setLayers(qreal v);

signals:
    void changed();

private:
    void loadFromCaelestiaConfig();
    void setupWatcher();

    bool m_enabled = false;
    bool m_hasUserOverride = false;
    bool m_userEnabled = false;
    qreal m_base = 0.85;
    qreal m_layers = 0.40;
    QString m_configDir;
    QString m_configFile;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};

class Tokens : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(qreal uiScale READ uiScale WRITE setUiScale BINDABLE bindableUiScale NOTIFY uiScaleChanged)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled WRITE setAnimationsEnabled NOTIFY animationsEnabledChanged)
    Q_PROPERTY(nest::theme::RoundingTokens* rounding READ rounding CONSTANT FINAL)
    Q_PROPERTY(nest::theme::SpacingTokens* spacing READ spacing CONSTANT FINAL)
    Q_PROPERTY(nest::theme::PaddingTokens* padding READ padding CONSTANT FINAL)
    Q_PROPERTY(nest::theme::AnimTokens* anim READ anim CONSTANT FINAL)
    Q_PROPERTY(nest::theme::FontTokens* font READ font CONSTANT FINAL)
    Q_PROPERTY(nest::theme::TransparencyTokens* transparency READ transparency CONSTANT FINAL)

public:
    static Tokens* instance();
    static Tokens* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);

    [[nodiscard]] qreal uiScale() const { return m_uiScale.value(); }
    QBindable<qreal> bindableUiScale() { return &m_uiScale; }
    void setUiScale(qreal scale);
    void setFontStyle(const QString& style);
    [[nodiscard]] bool animationsEnabled() const { return m_animationsEnabled; }
    void setAnimationsEnabled(bool enabled);
    Q_INVOKABLE int dp(qreal px) const;

    [[nodiscard]] RoundingTokens* rounding() const { return m_rounding; }
    [[nodiscard]] SpacingTokens* spacing() const { return m_spacing; }
    [[nodiscard]] PaddingTokens* padding() const { return m_padding; }
    [[nodiscard]] AnimTokens* anim() const { return m_anim; }
    [[nodiscard]] FontTokens* font() const { return m_font; }
    [[nodiscard]] TransparencyTokens* transparency() const { return m_transparency; }

signals:
    void uiScaleChanged();
    void animationsEnabledChanged();

private:
    explicit Tokens(QObject* parent = nullptr);

    Q_OBJECT_BINDABLE_PROPERTY_WITH_ARGS(Tokens, qreal, m_uiScale, 1.0, &Tokens::uiScaleChanged)
    bool m_animationsEnabled = true;
    RoundingTokens* m_rounding;
    SpacingTokens* m_spacing;
    PaddingTokens* m_padding;
    AnimTokens* m_anim;
    FontTokens* m_font;
    TransparencyTokens* m_transparency;
};

} // namespace nest::theme
