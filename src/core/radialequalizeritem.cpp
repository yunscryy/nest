#include "radialequalizeritem.hpp"

#include "audiospectrum.hpp"

#include <qmetaobject.h>
#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgnode.h>
#include <qsgvertexcolormaterial.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace nest::core {

namespace {

constexpr int kCapSegments = 12;
constexpr int kRingRounded = 2 * (kCapSegments + 1);
constexpr int kRingFlat = 4;
constexpr int kTrianglesPerBarRounded = kRingRounded * 3;
constexpr int kTrianglesPerBarFlat = kRingFlat * 3;

} // namespace

RadialEqualizerItem::RadialEqualizerItem(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents, true);
}

void RadialEqualizerItem::setSpectrum(AudioSpectrum* spectrum) {
    if (m_spectrum == spectrum)
        return;
    if (m_spectrum)
        disconnect(m_spectrum, nullptr, this, nullptr);
    m_spectrum = spectrum;
    if (m_spectrum)
        connect(m_spectrum, &AudioSpectrum::valuesChanged, this, &QQuickItem::update);
    emit spectrumChanged();
    update();
}

void RadialEqualizerItem::setShapeSource(QObject* source) {
    if (m_shapeSource == source)
        return;
    m_shapeSource = source;
    m_lutValid = false;
    emit shapeSourceChanged();
    update();
}

void RadialEqualizerItem::setShapeRotation(qreal rot) {
    if (qFuzzyCompare(1.0 + m_shapeRotation, 1.0 + rot))
        return;
    m_shapeRotation = rot;
    emit shapeRotationChanged();
    update();
}

void RadialEqualizerItem::setCoverSize(qreal size) {
    if (qFuzzyCompare(1.0 + m_coverSize, 1.0 + size))
        return;
    m_coverSize = size;
    m_lutValid = false;
    emit coverSizeChanged();
    update();
}

void RadialEqualizerItem::setBarSpacing(qreal spacing) {
    if (qFuzzyCompare(1.0 + m_barSpacing, 1.0 + spacing))
        return;
    m_barSpacing = spacing;
    emit barSpacingChanged();
    update();
}

void RadialEqualizerItem::setStrokeWidth(qreal width) {
    if (qFuzzyCompare(1.0 + m_strokeWidth, 1.0 + width))
        return;
    m_strokeWidth = width;
    emit strokeWidthChanged();
    update();
}

void RadialEqualizerItem::setColor(const QColor& color) {
    if (m_color == color)
        return;
    m_color = color;
    emit colorChanged();
    update();
}

void RadialEqualizerItem::setRoundedCaps(bool rounded) {
    if (m_roundedCaps == rounded)
        return;
    m_roundedCaps = rounded;
    emit roundedCapsChanged();
    update();
}

void RadialEqualizerItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

void RadialEqualizerItem::rebuildShapeLut() {
    m_lutValid = false;
    if (!m_shapeSource || m_coverSize <= 0.0)
        return;
    const qreal baseRot = m_shapeSource->property("rotation").toReal();
    qreal testVal = 0.0;
    if (!QMetaObject::invokeMethod(m_shapeSource.data(), "distanceAtAngle",
            Qt::DirectConnection, Q_RETURN_ARG(qreal, testVal), Q_ARG(qreal, baseRot))) {
        return;
    }
    m_lut[0] = testVal > 0.0 ? testVal : (m_coverSize * 0.5);
    for (int d = 1; d < 360; ++d) {
        qreal dist = 0.0;
        QMetaObject::invokeMethod(m_shapeSource.data(), "distanceAtAngle",
            Qt::DirectConnection, Q_RETURN_ARG(qreal, dist),
            Q_ARG(qreal, static_cast<qreal>(d) + baseRot));
        m_lut[static_cast<size_t>(d)] = dist > 0.0 ? dist : (m_coverSize * 0.5);
    }
    m_lutCoverSize = m_coverSize;
    m_lutValid = true;
}

qreal RadialEqualizerItem::sampleShapeDistance(qreal unrotatedDeg) const {
    if (!m_lutValid)
        return m_coverSize * 0.5;
    qreal wrapped = std::fmod(unrotatedDeg, 360.0);
    if (wrapped < 0.0)
        wrapped += 360.0;
    const int i0 = static_cast<int>(wrapped) % 360;
    const int i1 = (i0 + 1) % 360;
    const qreal frac = wrapped - std::floor(wrapped);
    return m_lut[static_cast<size_t>(i0)] * (1.0 - frac) + m_lut[static_cast<size_t>(i1)] * frac;
}

QSGNode* RadialEqualizerItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    const qreal w = width();
    const qreal h = height();
    if (w <= 1.0 || h <= 1.0) {
        delete oldNode;
        return nullptr;
    }

    if (!m_lutValid || !qFuzzyCompare(1.0 + m_lutCoverSize, 1.0 + m_coverSize))
        rebuildShapeLut();

    constexpr int bars = AudioSpectrum::kBarCount;
    const int ringCount = m_roundedCaps ? kRingRounded : kRingFlat;
    const int trisPerBar = m_roundedCaps ? kTrianglesPerBarRounded : kTrianglesPerBarFlat;
    const int vertCount = bars * trisPerBar * 3;

    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    if (!node) {
        node = new QSGGeometryNode();
        auto* geom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), vertCount);
        geom->setDrawingMode(QSGGeometry::DrawTriangles);
        geom->setVertexDataPattern(QSGGeometry::DynamicPattern);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* mat = new QSGVertexColorMaterial();
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    QSGGeometry* geom = node->geometry();
    if (geom->vertexCount() != vertCount)
        geom->allocate(vertCount);

    const float alphaF = std::clamp(m_color.alphaF(), 0.0f, 1.0f);
    const auto cr = static_cast<uint8_t>(std::clamp<long>(std::lround(m_color.redF() * alphaF * 255.0), 0, 255));
    const auto cg = static_cast<uint8_t>(std::clamp<long>(std::lround(m_color.greenF() * alphaF * 255.0), 0, 255));
    const auto cb = static_cast<uint8_t>(std::clamp<long>(std::lround(m_color.blueF() * alphaF * 255.0), 0, 255));
    const auto ca = static_cast<uint8_t>(std::clamp<long>(std::lround(alphaF * 255.0), 0, 255));

    auto* pts = geom->vertexDataAsColoredPoint2D();
    int vIdx = 0;

    auto emitColoredTri = [&](float x0, float y0, uint8_t r0, uint8_t g0, uint8_t b0, uint8_t a0,
                              float x1, float y1, uint8_t r1, uint8_t g1, uint8_t b1, uint8_t a1,
                              float x2, float y2, uint8_t r2, uint8_t g2, uint8_t b2, uint8_t a2) {
        pts[vIdx++].set(x0, y0, r0, g0, b0, a0);
        pts[vIdx++].set(x1, y1, r1, g1, b1, a1);
        pts[vIdx++].set(x2, y2, r2, g2, b2, a2);
    };

    const qreal dpr = window() ? std::max<qreal>(1.0, window()->effectiveDevicePixelRatio()) : 1.0;
    const qreal aa = 1.15 / dpr;

    const qreal cx = w * 0.5;
    const qreal cy = h * 0.5;
    const qreal halfW = std::max(0.5, m_strokeWidth * 0.5);
    const qreal innerHalfW = std::max(0.2, halfW - aa * 0.5);
    const qreal outerHalfW = halfW + aa * 0.5;
    const qreal maxMag = std::max(8.0, (w - m_coverSize) * 0.5 - m_barSpacing);
    const auto* rawBars = m_spectrum ? &m_spectrum->rawBars() : nullptr;

    std::array<float, kRingRounded> ix{};
    std::array<float, kRingRounded> iy{};
    std::array<float, kRingRounded> ox{};
    std::array<float, kRingRounded> oy{};

    for (int i = 0; i < bars; ++i) {
        const qreal rawV = rawBars ? (*rawBars)[static_cast<size_t>(i)] : 0.01;
        const qreal v = std::clamp(rawV, 0.01, 1.0);
        const qreal angle = static_cast<qreal>(i) * 2.0 * std::numbers::pi / static_cast<qreal>(bars);
        const qreal sDist = sampleShapeDistance(static_cast<qreal>(i) * 360.0 / static_cast<qreal>(bars) + 90.0 - m_shapeRotation);
        const qreal startR = sDist + m_barSpacing + halfW;
        const qreal endR = startR + v * maxMag;

        const qreal c = std::cos(angle);
        const qreal s = std::sin(angle);

        const qreal sx = cx + startR * c;
        const qreal sy = cy + startR * s;
        const qreal ex = cx + endR * c;
        const qreal ey = cy + endR * s;
        const float mx = static_cast<float>((sx + ex) * 0.5);
        const float my = static_cast<float>((sy + ey) * 0.5);

        if (m_roundedCaps) {
            int pIdx = 0;
            const qreal baseStart = angle + std::numbers::pi * 0.5;
            for (int seg = 0; seg <= kCapSegments; ++seg) {
                const qreal a = baseStart + std::numbers::pi * static_cast<qreal>(seg) / kCapSegments;
                const qreal ac = std::cos(a);
                const qreal as = std::sin(a);
                ix[pIdx] = static_cast<float>(sx + innerHalfW * ac);
                iy[pIdx] = static_cast<float>(sy + innerHalfW * as);
                ox[pIdx] = static_cast<float>(sx + outerHalfW * ac);
                oy[pIdx] = static_cast<float>(sy + outerHalfW * as);
                ++pIdx;
            }
            const qreal baseEnd = angle - std::numbers::pi * 0.5;
            for (int seg = 0; seg <= kCapSegments; ++seg) {
                const qreal a = baseEnd + std::numbers::pi * static_cast<qreal>(seg) / kCapSegments;
                const qreal ac = std::cos(a);
                const qreal as = std::sin(a);
                ix[pIdx] = static_cast<float>(ex + innerHalfW * ac);
                iy[pIdx] = static_cast<float>(ey + innerHalfW * as);
                ox[pIdx] = static_cast<float>(ex + outerHalfW * ac);
                oy[pIdx] = static_cast<float>(ey + outerHalfW * as);
                ++pIdx;
            }
        } else {
            const qreal halfLen = std::max(0.25, (endR - startR) * 0.5);
            const qreal inLen = std::max(0.05, halfLen - aa * 0.5);
            const qreal outLen = halfLen + aa * 0.5;
            const qreal px = -s;
            const qreal py = c;

            // CCW around (mx, my): -radial/-perp, +radial/-perp, +radial/+perp, -radial/+perp
            ix[0] = static_cast<float>(mx - c * inLen - px * innerHalfW);
            iy[0] = static_cast<float>(my - s * inLen - py * innerHalfW);
            ox[0] = static_cast<float>(mx - c * outLen - px * outerHalfW);
            oy[0] = static_cast<float>(my - s * outLen - py * outerHalfW);

            ix[1] = static_cast<float>(mx + c * inLen - px * innerHalfW);
            iy[1] = static_cast<float>(my + s * inLen - py * innerHalfW);
            ox[1] = static_cast<float>(mx + c * outLen - px * outerHalfW);
            oy[1] = static_cast<float>(my + s * outLen - py * outerHalfW);

            ix[2] = static_cast<float>(mx + c * inLen + px * innerHalfW);
            iy[2] = static_cast<float>(my + s * inLen + py * innerHalfW);
            ox[2] = static_cast<float>(mx + c * outLen + px * outerHalfW);
            oy[2] = static_cast<float>(my + s * outLen + py * outerHalfW);

            ix[3] = static_cast<float>(mx - c * inLen + px * innerHalfW);
            iy[3] = static_cast<float>(my - s * inLen + py * innerHalfW);
            ox[3] = static_cast<float>(mx - c * outLen + px * outerHalfW);
            oy[3] = static_cast<float>(my - s * outLen + py * outerHalfW);
        }

        for (int k = 0; k < ringCount; ++k) {
            const int kn = (k + 1) % ringCount;
            // Solid core triangle
            emitColoredTri(
                mx, my, cr, cg, cb, ca,
                ix[k], iy[k], cr, cg, cb, ca,
                ix[kn], iy[kn], cr, cg, cb, ca);
            // Outer analytic antialiasing feather quad (2 triangles)
            emitColoredTri(
                ix[k], iy[k], cr, cg, cb, ca,
                ix[kn], iy[kn], cr, cg, cb, ca,
                ox[kn], oy[kn], 0, 0, 0, 0);
            emitColoredTri(
                ix[k], iy[k], cr, cg, cb, ca,
                ox[kn], oy[kn], 0, 0, 0, 0,
                ox[k], oy[k], 0, 0, 0, 0);
        }
    }

    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

} // namespace nest::core
