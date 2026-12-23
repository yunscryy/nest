#include "tokens.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qfontdatabase.h>
#include <qguiapplication.h>
#include <qhash.h>
#include <qjsengine.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qpoint.h>
#include <qqmlengine.h>
#include <qstandardpaths.h>

namespace nest::theme {

namespace {

bool isCaelestiaSession() {
    if (!qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE") ||
        !qEnvironmentVariableIsEmpty("CAELESTIA_STATE_DIR")) {
        return true;
    }
    const QString desktop = (qEnvironmentVariable("XDG_CURRENT_DESKTOP") + QLatin1Char(' ') +
                             qEnvironmentVariable("XDG_SESSION_DESKTOP")).toLower();
    return desktop.contains(QStringLiteral("caelestia")) || desktop.contains(QStringLiteral("hyprland"));
}

QString pickFontFamily(const QStringList& candidates, const QString& fallback) {
    const QStringList available = QFontDatabase::families();
    for (const QString& candidate : candidates) {
        for (const QString& fam : available) {
            if (fam.compare(candidate, Qt::CaseInsensitive) == 0)
                return fam;
        }
    }
    return fallback;
}

} // namespace

RoundingTokens::RoundingTokens(QObject* parent)
    : QObject(parent) {}

void RoundingTokens::setScale(qreal s) {
    if (qFuzzyCompare(m_scale + 1.0, s + 1.0))
        return;
    m_scale = s;
    emit valuesChanged();
}

SpacingTokens::SpacingTokens(QObject* parent)
    : QObject(parent) {}

void SpacingTokens::setScale(qreal s) {
    if (qFuzzyCompare(m_scale + 1.0, s + 1.0))
        return;
    m_scale = s;
    emit valuesChanged();
}

PaddingTokens::PaddingTokens(QObject* parent)
    : QObject(parent) {}

void PaddingTokens::setScale(qreal s) {
    if (qFuzzyCompare(m_scale + 1.0, s + 1.0))
        return;
    m_scale = s;
    emit valuesChanged();
}

AnimDurationTokens::AnimDurationTokens(QObject* parent)
    : QObject(parent) {}

void AnimDurationTokens::setScale(qreal s) {
    if (qFuzzyCompare(m_scale + 1.0, s + 1.0))
        return;
    m_scale = s;
    emit valuesChanged();
}

AnimTokens::AnimTokens(QObject* parent)
    : QObject(parent)
    , m_durations(new AnimDurationTokens(this))
    , m_emphasized(buildCurve({ 0.05, 0, 2.0 / 15.0, 0.06, 1.0 / 6.0, 0.4, 5.0 / 24.0, 0.82, 0.25, 1, 1, 1 }))
    , m_emphasizedAccel(buildCurve({ 0.3, 0, 0.8, 0.15, 1, 1 }))
    , m_emphasizedDecel(buildCurve({ 0.05, 0.7, 0.1, 1, 1, 1 }))
    , m_standard(buildCurve({ 0.2, 0, 0, 1, 1, 1 }))
    , m_standardAccel(buildCurve({ 0.3, 0, 1, 1, 1, 1 }))
    , m_standardDecel(buildCurve({ 0, 0, 0, 1, 1, 1 }))
    , m_expressiveFastSpatial(buildCurve({ 0.42, 1.67, 0.21, 0.9, 1, 1 }))
    , m_expressiveDefaultSpatial(buildCurve({ 0.38, 1.21, 0.22, 1, 1, 1 }))
    , m_expressiveSlowSpatial(buildCurve({ 0.39, 1.29, 0.35, 0.98, 1, 1 }))
    , m_expressiveFastEffects(buildCurve({ 0.31, 0.94, 0.34, 1, 1, 1 }))
    , m_expressiveDefaultEffects(buildCurve({ 0.34, 0.8, 0.34, 1, 1, 1 }))
    , m_expressiveSlowEffects(buildCurve({ 0.34, 0.88, 0.34, 1, 1, 1 })) {}

QEasingCurve AnimTokens::buildCurve(const QList<qreal>& points) {
    QEasingCurve curve(QEasingCurve::BezierSpline);
    for (int i = 0; i + 5 < points.size(); i += 6) {
        curve.addCubicBezierSegment(QPointF(points[i], points[i + 1]), QPointF(points[i + 2], points[i + 3]),
            QPointF(points[i + 4], points[i + 5]));
    }
    return curve;
}

FontBuilders::FontBuilders(const FontStyle* style, QObject* parent)
    : QObject(parent)
    , m_style(style) {
    connect(style, &FontStyle::fontsChanged, this, &FontBuilders::buildersChanged);
}

FontBuilder FontBuilders::large() const {
    return FontBuilder(m_style->large());
}

FontBuilder FontBuilders::medium() const {
    return FontBuilder(m_style->medium());
}

FontBuilder FontBuilders::small() const {
    return FontBuilder(m_style->small());
}

IconFontBuilders::IconFontBuilders(const IconFontStyle* style, QObject* parent)
    : QObject(parent)
    , m_style(style) {
    connect(style, &IconFontStyle::fontsChanged, this, &IconFontBuilders::buildersChanged);
}

FontBuilder IconFontBuilders::extraLarge() const {
    return FontBuilder(m_style->extraLarge());
}

FontBuilder IconFontBuilders::large() const {
    return FontBuilder(m_style->large());
}

FontBuilder IconFontBuilders::medium() const {
    return FontBuilder(m_style->medium());
}

FontBuilder IconFontBuilders::small() const {
    return FontBuilder(m_style->small());
}

FontStyle::FontStyle(QObject* parent)
    : QObject(parent)
    , m_builders(new FontBuilders(this, this)) {}

void FontStyle::setFonts(const QFont& large, const QFont& medium, const QFont& small) {
    m_large = large;
    m_medium = medium;
    m_small = small;
    emit fontsChanged();
}

IconFontStyle::IconFontStyle(QObject* parent)
    : QObject(parent)
    , m_builders(new IconFontBuilders(this, this)) {}

void IconFontStyle::setIconFonts(
    const QFont& extraLarge, const QFont& large, const QFont& medium, const QFont& small) {
    m_extraLarge = extraLarge;
    m_large = large;
    m_medium = medium;
    m_small = small;
    emit fontsChanged();
}

void IconFontStyle::setFamilies(const QString& family, const QString& filledFamily) {
    m_family = family;
    m_filledFamily = filledFamily;
}

FontBuilder IconFontStyle::size(qreal pointSize) const {
    return FontBuilder(m_small).size(pointSize);
}

QFont FontTokens::makeFont(const QStringList& families, qreal pointSize, float weight, float rond) {
    QFont f;
    if (families.size() > 1)
        f.setFamilies(families);
    else if (!families.isEmpty())
        f.setFamily(families.first());
    f.setPointSizeF(pointSize);
    f.setWeight(static_cast<QFont::Weight>(std::clamp(qRound(weight), 1, 1000)));
    f.setVariableAxis("wght", weight);
    if (rond >= 0.0f)
        f.setVariableAxis("ROND", rond);
    return f;
}

FontTokens::FontTokens(QObject* parent)
    : QObject(parent)
    , m_headline(new FontStyle(this))
    , m_title(new FontStyle(this))
    , m_body(new FontStyle(this))
    , m_label(new FontStyle(this))
    , m_mono(new FontStyle(this))
    , m_icon(new IconFontStyle(this)) {
    // Unified KittyTune Flex (Google Sans Flex 3.007 + full 6-axis Cyrillic)
    m_sansFamilies = { QStringLiteral("KittyTune Flex") };
    m_sansFamily = m_sansFamilies.first();

    const QString defaultMono = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    m_monoFamily = pickFontFamily(
        { QStringLiteral("CaskaydiaCove NF"), QStringLiteral("CaskaydiaCove Nerd Font"),
            QStringLiteral("JetBrains Mono"), QStringLiteral("Adwaita Mono"), QStringLiteral("Noto Sans Mono") },
        defaultMono);

    m_iconFamily = pickFontFamily(
        { QStringLiteral("Nest Material Symbols"), QStringLiteral("Material Symbols Rounded"),
            QStringLiteral("Material Symbols Outlined"), QStringLiteral("Material Symbols Sharp") },
        QStringLiteral("Nest Material Symbols"));

    const QString filledFamily = pickFontFamily(
        { QStringLiteral("Nest Material Symbols Filled") },
        m_iconFamily);
    m_icon->setFamilies(m_iconFamily, filledFamily);

    applyScale();
}

void FontTokens::setScale(qreal scale) {
    const qreal clamped = std::clamp(scale, 0.75, 1.50);
    if (qFuzzyCompare(m_scale + 1.0, clamped + 1.0))
        return;
    m_scale = clamped;
    applyScale();
}

void FontTokens::setStyle(const QString& style) {
    const QString norm = (style == QLatin1String("expressive")) ? QStringLiteral("expressive") : QStringLiteral("default");
    if (m_style == norm)
        return;
    m_style = norm;
    applyScale();
}

QFont FontTokens::badge(qreal pixelSize, int weight) const {
    QFont f;
    f.setFamilies(m_sansFamilies);
    const int px = std::max(1, qRound(pixelSize));
    const int w = std::clamp(weight, 100, 900);
    f.setPixelSize(px);
    f.setWeight(static_cast<QFont::Weight>(w));
    f.setVariableAxis("wght", static_cast<float>(w));
    f.setVariableAxis("ROND", 100.0f);
    return f;
}

void FontTokens::applyScale() {
    const qreal s = m_scale;
    const QStringList monoFams = { m_monoFamily };
    const QStringList iconFams = { m_iconFamily };
    const bool expr = (m_style == QLatin1String("expressive"));
    const float rond = expr ? 100.0f : 25.0f;
    const float wHeadline = expr ? 590.0f : 500.0f;
    const float wTitle = expr ? 580.0f : 500.0f;
    const float wBody = expr ? 490.0f : 400.0f;
    const float wLabel = expr ? 575.0f : 500.0f;
    const float wLabelSm = expr ? 490.0f : 400.0f;
    // Compact desktop-optimal Material 3 Expressive typography scale (in pt)
    m_headline->setFonts(makeFont(m_sansFamilies, 24.0 * s, wHeadline, rond),
        makeFont(m_sansFamilies, 20.0 * s, wHeadline, rond), makeFont(m_sansFamilies, 18.0 * s, wHeadline, rond));
    m_title->setFonts(makeFont(m_sansFamilies, 17.0 * s, wTitle, rond),
        makeFont(m_sansFamilies, 13.5 * s, wTitle, rond), makeFont(m_sansFamilies, 12.0 * s, wTitle, rond));
    m_body->setFonts(makeFont(m_sansFamilies, 13.0 * s, wBody, rond),
        makeFont(m_sansFamilies, 11.5 * s, wBody, rond), makeFont(m_sansFamilies, 10.5 * s, wBody, rond));
    m_label->setFonts(makeFont(m_sansFamilies, 11.5 * s, wLabel, rond),
        makeFont(m_sansFamilies, 10.0 * s, wLabel, rond), makeFont(m_sansFamilies, 9.5 * s, wLabelSm, rond));
    m_mono->setFonts(makeFont(monoFams, 12.5 * s, 400.0f, -1.0f),
        makeFont(monoFams, 11.0 * s, 400.0f, -1.0f), makeFont(monoFams, 10.0 * s, 400.0f, -1.0f));
    m_icon->setIconFonts(makeFont(iconFams, 32.0 * s, 400.0f, -1.0f),
        makeFont(iconFams, 20.0 * s, 400.0f, -1.0f), makeFont(iconFams, 16.0 * s, 400.0f, -1.0f),
        makeFont(iconFams, 14.0 * s, 400.0f, -1.0f));
}

TransparencyTokens::TransparencyTokens(QObject* parent)
    : QObject(parent) {
    QString cfgRoot = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfgRoot.isEmpty())
        cfgRoot = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation);
    if (cfgRoot.isEmpty())
        cfgRoot = QDir::homePath() + QStringLiteral("/.config");

    m_configDir = cfgRoot + QStringLiteral("/caelestia");
    m_configFile = m_configDir + QStringLiteral("/shell.json");

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(80);
    connect(&m_debounce, &QTimer::timeout, this, &TransparencyTokens::loadFromCaelestiaConfig);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this]() {
        setupWatcher();
        m_debounce.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this]() {
        setupWatcher();
        m_debounce.start();
    });

    setupWatcher();
    loadFromCaelestiaConfig();
}

void TransparencyTokens::setupWatcher() {
    const QStringList current = m_watcher.files() + m_watcher.directories();
    if (!current.isEmpty())
        m_watcher.removePaths(current);
    if (!isCaelestiaSession())
        return;
    if (QFileInfo::exists(m_configDir))
        m_watcher.addPath(m_configDir);
    if (QFileInfo::exists(m_configFile))
        m_watcher.addPath(m_configFile);
}

void TransparencyTokens::loadFromCaelestiaConfig() {
    bool newEnabled = false;
    qreal newBase = 0.85;
    qreal newLayers = 0.40;

    if (isCaelestiaSession()) {
        QFile f(m_configFile);
        if (f.exists() && f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QJsonObject app = doc.object().value(QStringLiteral("appearance")).toObject();
                const QJsonObject tr = app.value(QStringLiteral("transparency")).toObject();
                if (!tr.isEmpty()) {
                    newEnabled = tr.value(QStringLiteral("enabled")).toBool(false);
                    newBase = std::clamp(tr.value(QStringLiteral("base")).toDouble(0.85), 0.0, 1.0);
                    newLayers = std::clamp(tr.value(QStringLiteral("layers")).toDouble(0.40), 0.0, 1.0);
                }
            }
        }
    }

    if (m_hasUserOverride)
        newEnabled = m_userEnabled;

    const bool didChange = (m_enabled != newEnabled) ||
                           !qFuzzyCompare(m_base + 1.0, newBase + 1.0) ||
                           !qFuzzyCompare(m_layers + 1.0, newLayers + 1.0);
    m_enabled = newEnabled;
    m_base = newBase;
    m_layers = newLayers;
    if (didChange)
        emit changed();
}

void TransparencyTokens::setEnabled(bool v) {
    if (m_enabled == v)
        return;
    m_enabled = v;
    emit changed();
}

void TransparencyTokens::setUserOverride(bool enabled) {
    m_hasUserOverride = true;
    m_userEnabled = enabled;
    setEnabled(enabled);
}

void TransparencyTokens::clearUserOverride() {
    m_hasUserOverride = false;
    loadFromCaelestiaConfig();
}

void TransparencyTokens::setBase(qreal v) {
    if (qFuzzyCompare(m_base + 1.0, v + 1.0))
        return;
    m_base = v;
    emit changed();
}

void TransparencyTokens::setLayers(qreal v) {
    if (qFuzzyCompare(m_layers + 1.0, v + 1.0))
        return;
    m_layers = v;
    emit changed();
}

Tokens::Tokens(QObject* parent)
    : QObject(parent)
    , m_rounding(new RoundingTokens(this))
    , m_spacing(new SpacingTokens(this))
    , m_padding(new PaddingTokens(this))
    , m_anim(new AnimTokens(this))
    , m_font(new FontTokens(this))
    , m_transparency(new TransparencyTokens(this)) {}

void Tokens::setUiScale(qreal scale) {
    const qreal clamped = std::clamp(scale, 0.85, 1.30);
    if (qFuzzyCompare(m_uiScale.value() + 1.0, clamped + 1.0))
        return;
    m_uiScale.setValue(clamped);
    m_rounding->setScale(clamped);
    m_spacing->setScale(clamped);
    m_padding->setScale(clamped);
    m_font->setScale(clamped);
}

void Tokens::setFontStyle(const QString& style) {
    m_font->setStyle(style);
    if (QGuiApplication::instance())
        QGuiApplication::setFont(m_font->body()->medium());
}

void Tokens::setAnimationsEnabled(bool enabled) {
    if (m_animationsEnabled == enabled)
        return;
    m_animationsEnabled = enabled;
    emit animationsEnabledChanged();
}

int Tokens::dp(qreal px) const {
    return qRound(px * m_uiScale.value());
}

Tokens* Tokens::instance() {
    static Tokens s_instance;
    return &s_instance;
}

Tokens* Tokens::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine) {
    Q_UNUSED(qmlEngine);
    Q_UNUSED(jsEngine);
    Tokens* inst = instance();
    QJSEngine::setObjectOwnership(inst, QJSEngine::CppOwnership);
    return inst;
}

} // namespace nest::theme
