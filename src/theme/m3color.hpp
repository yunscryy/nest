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
    Vibrant,
    Expressive,
    Fidelity,
    FruitSalad,
    Monochrome,
    Neutral,
    Rainbow,
    Content,
};

struct M3SchemeColors {
    QHash<QString, QColor> roles;
};

M3Variant parseM3Variant(const QString& name);
QString normalizeM3VariantName(const QString& name);
QStringList allM3VariantNames();

/// Generate a complete Material Design 3 dynamic palette matching materialyoucolor 3.0.2
/// (Spec 2025 for tonalspot/vibrant/expressive/neutral, Spec 2021 for fidelity/fruitsalad/monochrome/rainbow/content)
/// plus Caelestia's neutral chroma (-15) & optional hard-flavour surface adjustments.
M3SchemeColors generateM3Scheme(uint32_t seedArgb, bool isDark, M3Variant variant, bool hardFlavour = false);
inline M3SchemeColors generateM3Scheme(const QColor& seed, bool isDark, const QString& variantName, bool hardFlavour = false) {
    const uint32_t argb = seed.isValid() ? static_cast<uint32_t>(seed.rgba() | 0xFF000000u) : 0xFF4285F4u;
    return generateM3Scheme(argb, isDark, parseM3Variant(variantName), hardFlavour);
}

/// Uniform-brightness M3 folder palette derived from a single accent colour.
struct FolderColors {
    QColor front;
    QColor back;
    QColor glyph;
};

/// Derive uniform-brightness M3 folder colors {frontPanel, backTop, innerGlyph} from a single accent color.
FolderColors deriveFolderColors(const QColor& accent);

} // namespace nest::theme
