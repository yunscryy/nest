#include "radialequalizeritem.hpp"

#include "audiospectrum.hpp"

#include <qmetaobject.h>
#include <qsgflatcolormaterial.h>
#include <qsggeometry.h>
#include <qsgnode.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nest::core {

namespace {

constexpr int kCapSegments = 6;
constexpr int kTrianglesPerBarRounded = 2 + kCapSegments * 2;
constexpr int kTrianglesPerBarFlat = 2;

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
    const int trisPerBar = m_roundedCaps ? kTrianglesPerBarRounded : kTrianglesPerBarFlat;
    const int vertCount = bars * trisPerBar * 3;

    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    if (!node) {
        node = new QSGGeometryNode();
        auto* geom = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), vertCount);
        geom->setDrawingMode(QSGGeometry::DrawTriangles);
        geom->setVertexDataPattern(QSGGeometry::DynamicPattern);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* mat = new QSGFlatColorMaterial();
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    QSGGeometry* geom = node->geometry();
    if (geom->vertexCount() != vertCount)
        geom->allocate(vertCount);

    auto* mat = static_cast<QSGFlatColorMaterial*>(node->material());
    if (mat->color() != m_color) {
        mat->setColor(m_color);
        node->markDirty(QSGNode::DirtyMaterial);
    }

    auto* pts = geom->vertexDataAsPoint2D();
    int vIdx = 0;

    auto emitTri = [&](float x0, float y0, float x1, float y1, float x2, float y2) {
        pts[vIdx++].set(x0, y0);
        pts[vIdx++].set(x1, y1);
        pts[vIdx++].set(x2, y2);
    };

    const qreal cx = w * 0.5;
    const qreal cy = h * 0.5;
    const qreal halfW = std::max(0.5, m_strokeWidth * 0.5);
    const qreal maxMag = std::max(8.0, (w - m_coverSize) * 0.5 - m_barSpacing);
    const auto* rawBars = m_spectrum ? &m_spectrum->rawBars() : nullptr;

    for (int i = 0; i < bars; ++i) {
        const qreal rawV = rawBars ? (*rawBars)[static_cast<size_t>(i)] : 0.01;
        const qreal v = std::clamp(rawV, 0.01, 1.0);
        const qreal angle = static_cast<qreal>(i) * 2.0 * std::numbers::pi / static_cast<qreal>(bars);
        const qreal sDist = sampleShapeDistance(static_cast<qreal>(i) * 360.0 / static_cast<qreal>(bars) + 90.0 - m_shapeRotation);
        const qreal startR = sDist + m_barSpacing + halfW;
        const qreal endR = startR + v * maxMag;

        const qreal c = std::cos(angle);
        const qreal s = std::sin(angle);
        const qreal px = -s * halfW;
        const qreal py = c * halfW;

        const float sx = static_cast<float>(cx + startR * c);
        const float sy = static_cast<float>(cy + startR * s);
        const float ex = static_cast<float>(cx + endR * c);
        const float ey = static_cast<float>(cy + endR * s);

        const float sx0 = static_cast<float>(sx - px);
        const float sy0 = static_cast<float>(sy - py);
        const float sx1 = static_cast<float>(sx + px);
        const float sy1 = static_cast<float>(sy + py);
        const float ex0 = static_cast<float>(ex - px);
        const float ey0 = static_cast<float>(ey - py);
        const float ex1 = static_cast<float>(ex + px);
        const float ey1 = static_cast<float>(ey + py);

        emitTri(sx0, sy0, sx1, sy1, ex1, ey1);
        emitTri(sx0, sy0, ex1, ey1, ex0, ey0);

        if (m_roundedCaps) {
            // Semicircular start cap facing (-c, -s)
            const qreal baseStart = angle + std::numbers::pi * 0.5;
            for (int seg = 0; seg < kCapSegments; ++seg) {
                const qreal a0 = baseStart + std::numbers::pi * static_cast<qreal>(seg) / kCapSegments;
                const qreal a1 = baseStart + std::numbers::pi * static_cast<qreal>(seg + 1) / kCapSegments;
                emitTri(sx, sy,
                    static_cast<float>(sx + halfW * std::cos(a0)),
                    static_cast<float>(sy + halfW * std::sin(a0)),
                    static_cast<float>(sx + halfW * std::cos(a1)),
                    static_cast<float>(sy + halfW * std::sin(a1)));
            }
            // Semicircular end cap facing (+c, +s)
            const qreal baseEnd = angle - std::numbers::pi * 0.5;
            for (int seg = 0; seg < kCapSegments; ++seg) {
                const qreal a0 = baseEnd + std::numbers::pi * static_cast<qreal>(seg) / kCapSegments;
                const qreal a1 = baseEnd + std::numbers::pi * static_cast<qreal>(seg + 1) / kCapSegments;
                emitTri(ex, ey,
                    static_cast<float>(ex + halfW * std::cos(a0)),
                    static_cast<float>(ey + halfW * std::sin(a0)),
                    static_cast<float>(ex + halfW * std::cos(a1)),
                    static_cast<float>(ey + halfW * std::sin(a1)));
            }
        }
    }

    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

} // namespace nest::core
