#include "fontbuilder.hpp"

#include <algorithm>

namespace nest::theme {

using Qt::StringLiterals::operator""_s;

FontBuilder::FontBuilder(const QFont& font)
    : m_font(font) {}

FontBuilder FontBuilder::family(const QString& family) {
    m_font.setFamily(family);
    return *this;
}

FontBuilder FontBuilder::size(qreal pointSize) {
    const qreal safeSize = std::max<qreal>(1.0, pointSize);
    m_font.setPointSizeF(safeSize);
    const float opsz = m_font.family().contains(QLatin1String("Material Symbols"), Qt::CaseInsensitive)
        ? std::clamp(static_cast<float>(safeSize), 20.0f, 48.0f)
        : static_cast<float>(safeSize);
    m_font.setVariableAxis("opsz", opsz);
    return *this;
}

FontBuilder FontBuilder::weight(QFont::Weight weight) {
    m_font.setWeight(weight);
    m_font.setVariableAxis("wght", static_cast<float>(weight));
    return *this;
}

FontBuilder FontBuilder::italic(bool on) {
    m_font.setItalic(on);
    return *this;
}

FontBuilder FontBuilder::stretch(int stretch) {
    m_font.setStretch(stretch);
    return *this;
}

FontBuilder FontBuilder::letterSpacing(qreal spacing, bool absolute) {
    m_font.setLetterSpacing(absolute ? QFont::AbsoluteSpacing : QFont::PercentageSpacing, spacing);
    return *this;
}

FontBuilder FontBuilder::capitalisation(QFont::Capitalization cap) {
    m_font.setCapitalization(cap);
    return *this;
}

FontBuilder FontBuilder::vaxis(const QString& tag, float value) {
    if (auto t = QFont::Tag::fromString(tag))
        m_font.setVariableAxis(*t, value);
    return *this;
}

FontBuilder FontBuilder::vaxes(const QVariantMap& axes) {
    for (auto it = axes.constBegin(); it != axes.constEnd(); ++it) {
        if (it.value().canConvert<float>()) {
            if (auto tag = QFont::Tag::fromString(it.key()))
                m_font.setVariableAxis(*tag, it.value().toFloat());
        }
    }
    return *this;
}

QFont FontBuilder::build() const {
    return m_font;
}

FontBuilder FontBuilder::fill(float value) {
    return vaxis(u"FILL"_s, value);
}

FontBuilder FontBuilder::grade(float value) {
    return vaxis(u"GRAD"_s, value);
}

FontBuilder FontBuilder::width(float value) {
    return vaxis(u"wdth"_s, value);
}

FontBuilder FontBuilder::scale(qreal factor) {
    const qreal base = m_font.pointSizeF() > 0 ? m_font.pointSizeF() : static_cast<qreal>(m_font.pointSize());
    return size(base * factor);
}

} // namespace nest::theme
