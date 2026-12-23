#pragma once

#include <qcolor.h>
#include <qhash.h>
#include <qstring.h>
#include <qstringlist.h>

#include <cstdint>
#include <utility>

namespace nest::theme {

enum class M3Variant {
    TonalSpot,
    Neutral,
    Vibrant,
    Expressive,
    Rainbow,
    FruitSalad,
    Monochrome,
    Fidelity,
    Content,
    Cmf,
};

struct M3SchemeColors {
    QHash<QString, QColor> roles;
};

M3Variant parseM3Variant(const QString& name);
QString normalizeM3VariantName(const QString& name);
QStringList allM3VariantNames();

double parseM3ContrastLevel(const QString& name);
QString normalizeM3ContrastName(const QString& name);
QStringList allM3ContrastNames();

/// Generate a complete Material Design 3 dynamic palette matching official
/// material-color-utilities / MaterialKolor specs:
/// - Spec 2025: tonalspot, neutral, vibrant, expressive
/// - Spec 2021: rainbow, fruitsalad, monochrome, fidelity, content
/// - Spec 2026: cmf
/// Contrast levels: reduced (-1.0), standard (0.0), medium (0.5), high (1.0).
/// When caelestiaLegacy is true, applies Caelestia's neutral chroma (-15) and optional hard-flavour adjustments.
M3SchemeColors generateM3Scheme(uint32_t seedArgb, bool isDark, M3Variant variant,
    double contrastLevel = 0.0, bool hardFlavour = false, bool caelestiaLegacy = false);
inline M3SchemeColors generateM3Scheme(const QColor& seed, bool isDark, const QString& variantName,
    double contrastLevel = 0.0, bool hardFlavour = false, bool caelestiaLegacy = false) {
    const uint32_t argb = seed.isValid() ? static_cast<uint32_t>(seed.rgba() | 0xFF000000u) : 0xFF4285F4u;
    return generateM3Scheme(argb, isDark, parseM3Variant(variantName), contrastLevel, hardFlavour, caelestiaLegacy);
}

/// Uniform-brightness M3 folder palette derived from a single accent colour.
struct FolderColors {
    QColor front;
    QColor back;
    QColor glyph;
};

/// Derive uniform-brightness M3 folder colors {frontPanel, backTop, innerGlyph} from a single accent color.
FolderColors deriveFolderColors(const QColor& accent, bool isLight = false);

} // namespace nest::theme
