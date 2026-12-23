#include "wavyline.hpp"

#include <QtMath>
#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgnode.h>
#include <qsgvertexcolormaterial.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace nest::ui {

WavyLine::WavyLine(QQuickItem* parent)
    : QQuickItem(parent)
    , m_lineWidth(4)
    , m_amplitudeMultiplier(0.5)
    , m_frequency(6)
    , m_startX(0)
    , m_fullLength(0)
    , m_color(Qt::white)
    , m_waveProgress(0)
    , m_pathType(PathType::Linear)
    , m_startAngle(0)
    , m_fullAngle(360)
    , m_radius(-1)
    , m_value(1)
    , m_startAngleRad(0)
    , m_fullAngleRad(2 * M_PI) {
    setFlag(ItemHasContents, true);
}

int WavyLine::lineWidth() const { return m_lineWidth; }
void WavyLine::setLineWidth(int lineWidth) {
    if (m_lineWidth != lineWidth) {
        m_lineWidth = lineWidth;
        emit lineWidthChanged();
        update();
    }
}

qreal WavyLine::amplitudeMultiplier() const { return m_amplitudeMultiplier; }
void WavyLine::setAmplitudeMultiplier(qreal amplitudeMultiplier) {
    if (!qFuzzyCompare(m_amplitudeMultiplier + 1.0, amplitudeMultiplier + 1.0)) {
        m_amplitudeMultiplier = amplitudeMultiplier;
        emit amplitudeMultiplierChanged();
        update();
    }
}

int WavyLine::frequency() const { return m_frequency; }
void WavyLine::setFrequency(int frequency) {
    if (m_frequency != frequency) {
        m_frequency = frequency;
        emit frequencyChanged();
        update();
    }
}

qreal WavyLine::waveLength() const { return m_waveLength; }
void WavyLine::setWaveLength(qreal waveLength) {
    if (!qFuzzyCompare(m_waveLength + 1.0, waveLength + 1.0)) {
        m_waveLength = waveLength;
        emit waveLengthChanged();
        update();
    }
}

qreal WavyLine::startX() const { return m_startX; }
void WavyLine::setStartX(qreal startX) {
    if (!qFuzzyCompare(m_startX + 1.0, startX + 1.0)) {
        m_startX = startX;
        emit startXChanged();
        update();
    }
}

qreal WavyLine::fullLength() const { return m_fullLength; }
void WavyLine::setFullLength(qreal fullLength) {
    if (!qFuzzyCompare(m_fullLength + 1.0, fullLength + 1.0)) {
        m_fullLength = fullLength;
        emit fullLengthChanged();
        update();
    }
}

QColor WavyLine::color() const { return m_color; }
void WavyLine::setColor(const QColor& color) {
    if (m_color != color) {
        m_color = color;
        emit colorChanged();
        update();
    }
}

qreal WavyLine::waveProgress() const { return m_waveProgress; }
void WavyLine::setWaveProgress(qreal progress) {
    if (!qFuzzyCompare(m_waveProgress + 1.0, progress + 1.0)) {
        m_waveProgress = progress;
        emit waveProgressChanged();
        update();
    }
}

WavyLine::PathType WavyLine::pathType() const { return m_pathType; }
void WavyLine::setPathType(PathType pathType) {
    if (m_pathType != pathType) {
        m_pathType = pathType;
        emit pathTypeChanged();
        update();
    }
}

qreal WavyLine::startAngle() const { return m_startAngle; }
void WavyLine::setStartAngle(qreal startAngle) {
    if (!qFuzzyCompare(m_startAngle + 1.0, startAngle + 1.0)) {
        m_startAngle = startAngle;
        m_startAngleRad = startAngle * M_PI / 180.0;
        emit startAngleChanged();
        update();
    }
}

qreal WavyLine::fullAngle() const { return m_fullAngle; }
void WavyLine::setFullAngle(qreal fullAngle) {
    if (!qFuzzyCompare(m_fullAngle + 1.0, fullAngle + 1.0)) {
        m_fullAngle = fullAngle;
        m_fullAngleRad = fullAngle * M_PI / 180.0;
        emit fullAngleChanged();
        update();
    }
}

qreal WavyLine::radius() const { return m_radius; }
void WavyLine::setRadius(qreal radius) {
    if (!qFuzzyCompare(m_radius + 1.0, radius + 1.0)) {
        m_radius = radius;
        emit radiusChanged();
        update();
    }
}

qreal WavyLine::value() const { return m_value; }
void WavyLine::setValue(qreal value) {
    const qreal clamped = std::clamp<qreal>(value, 0.0, 1.0);
    if (!qFuzzyCompare(m_value + 1.0, clamped + 1.0)) {
        m_value = clamped;
        emit valueChanged();
        update();
    }
}

void WavyLine::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

// Pure GPU scene-graph ribbon with 1px analytic antialiasing (QSGVertexColorMaterial + DrawTriangles)
// and smooth 12-segment semicircle caps: zero QImage reallocations and crisp edges without MSAA.
QSGNode* WavyLine::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) {
    const qreal w = width();
    const qreal h = height();
    if (w <= 1.0 || h <= 1.0 || m_value <= 0.001 || m_color.alphaF() <= 0.001) {
        delete oldNode;
        return nullptr;
    }

    const qreal dpr = window() ? std::max<qreal>(0.5, window()->effectiveDevicePixelRatio()) : 1.0;
    const qreal aa = std::clamp<qreal>(1.0 / dpr, 0.65, 1.25);

    const float af = static_cast<float>(std::clamp<qreal>(m_color.alphaF(), 0.0, 1.0));
    const uchar cr = static_cast<uchar>(std::lround(std::clamp<qreal>(m_color.redF(), 0.0, 1.0) * af * 255.0));
    const uchar cg = static_cast<uchar>(std::lround(std::clamp<qreal>(m_color.greenF(), 0.0, 1.0) * af * 255.0));
    const uchar cb = static_cast<uchar>(std::lround(std::clamp<qreal>(m_color.blueF(), 0.0, 1.0) * af * 255.0));
    const uchar ca = static_cast<uchar>(std::lround(af * 255.0));

    auto setV = [](QSGGeometry::ColoredPoint2D& pt, qreal x, qreal y, uchar r, uchar g, uchar b, uchar a) {
        pt.set(static_cast<float>(x), static_cast<float>(y), r, g, b, a);
    };

    std::vector<QPointF> centerPts;
    const qreal amplitude = m_lineWidth * m_amplitudeMultiplier;
    const qreal phase = m_waveProgress * 2.0 * M_PI;
    const qreal halfW = std::max<qreal>(0.75, m_lineWidth * 0.5);
    bool dotOnly = false;
    QPointF dotCenter;
    qreal dotRadius = halfW;

    if (m_pathType == PathType::Arc) {
        if (m_fullAngleRad <= 0.0) {
            delete oldNode;
            return nullptr;
        }
        const qreal cx = w * 0.5;
        const qreal cy = h * 0.5;
        const qreal rad = m_radius > 0 ? m_radius : (std::min(w, h) - m_lineWidth - 2.0 * amplitude) * 0.5;
        if (rad <= 0.0) {
            delete oldNode;
            return nullptr;
        }
        const qreal arcLen = rad * m_fullAngleRad;
        const qreal len = m_fullLength > 0 ? m_fullLength : arcLen;
        const qreal drawAngleRad = m_fullAngleRad * m_value;
        const int segs = std::clamp<int>(qCeil(rad * drawAngleRad * 1.25), 24, 360);
        centerPts.reserve(segs + 1);
        for (int i = 0; i <= segs; ++i) {
            const qreal theta = m_startAngleRad + drawAngleRad * (static_cast<qreal>(i) / segs);
            const qreal s = (theta - m_startAngleRad) * rad;
            const qreal phi = m_frequency * 2.0 * M_PI * (s + m_startX) / len + phase;
            const qreal r = rad + amplitude * std::sin(phi);
            centerPts.emplace_back(cx + r * std::cos(theta), cy + r * std::sin(theta));
        }
    } else {
        const qreal centerY = h * 0.5;
        const qreal len = m_fullLength > 0 ? m_fullLength : std::max<qreal>(1.0, w);
        const qreal start = halfW;
        const qreal targetRight = w * m_value;
        const qreal drawEnd = targetRight - halfW;
        if (drawEnd <= start + 0.25) {
            if (targetRight >= 2.0) {
                dotOnly = true;
                dotRadius = std::min(halfW, targetRight * 0.5);
                qreal dotY = centerY;
                if (amplitude > 0.0001) {
                    const qreal theta = (m_waveLength > 0.5)
                        ? (2.0 * M_PI * (dotRadius + m_startX) / m_waveLength + phase)
                        : (m_frequency * 2.0 * M_PI * (dotRadius + m_startX) / len + phase);
                    dotY += amplitude * std::sin(theta);
                }
                dotCenter = QPointF(dotRadius, dotY);
            } else {
                delete oldNode;
                return nullptr;
            }
        } else {
            const qreal span = drawEnd - start;
            if (amplitude <= 0.0001) {
                centerPts.emplace_back(start, centerY);
                centerPts.emplace_back(drawEnd, centerY);
            } else {
                const qreal step = 1.5;
                const int segs = std::clamp<int>(static_cast<int>(std::ceil(span / step)), 8, 480);
                centerPts.reserve(segs + 1);
                for (int i = 0; i <= segs; ++i) {
                    const qreal x = start + span * (static_cast<qreal>(i) / segs);
                    const qreal theta = (m_waveLength > 0.5)
                        ? (2.0 * M_PI * (x + m_startX) / m_waveLength + phase)
                        : (m_frequency * 2.0 * M_PI * (x + m_startX) / len + phase);
                    centerPts.emplace_back(x, centerY + amplitude * std::sin(theta));
                }
            }
        }
    }

    const qreal innerHW = dotOnly ? std::max<qreal>(0.0, dotRadius - 0.5 * aa) : std::max<qreal>(0.0, halfW - 0.5 * aa);
    const qreal outerHW = dotOnly ? (dotRadius + 0.5 * aa) : (halfW + 0.5 * aa);

    constexpr int kCapSegs = 12;
    constexpr int kDotSegs = 24;
    const int n = static_cast<int>(centerPts.size());
    if (!dotOnly && n < 2) {
        delete oldNode;
        return nullptr;
    }

    // Triangle counts:
    //   body: (n - 1) * (2 core + 4 AA) = (n - 1) * 6 triangles -> (n - 1) * 18 verts
    //   each cap: kCapSegs * (1 core + 2 AA) = kCapSegs * 3 triangles -> kCapSegs * 9 verts
    const int totalVerts = dotOnly
        ? (kDotSegs * 9)
        : ((n - 1) * 18 + 2 * kCapSegs * 9);

    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    if (!node) {
        node = new QSGGeometryNode();
        auto* geom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), totalVerts);
        geom->setDrawingMode(QSGGeometry::DrawTriangles);
        geom->setVertexDataPattern(QSGGeometry::DynamicPattern);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* mat = new QSGVertexColorMaterial();
        mat->setFlag(QSGMaterial::Blending);
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    QSGGeometry* geom = node->geometry();
    if (geom->vertexCount() != totalVerts)
        geom->allocate(totalVerts);

    auto* v = geom->vertexDataAsColoredPoint2D();
    int vi = 0;

    auto emitTri = [&](qreal x0, qreal y0, uchar a0,
                       qreal x1, qreal y1, uchar a1,
                       qreal x2, qreal y2, uchar a2) {
        setV(v[vi++], x0, y0, a0 ? cr : 0, a0 ? cg : 0, a0 ? cb : 0, a0);
        setV(v[vi++], x1, y1, a1 ? cr : 0, a1 ? cg : 0, a1 ? cb : 0, a1);
        setV(v[vi++], x2, y2, a2 ? cr : 0, a2 ? cg : 0, a2 ? cb : 0, a2);
    };

    auto emitQuad = [&](const QPointF& p0, uchar a0, const QPointF& p1, uchar a1,
                        const QPointF& p2, uchar a2, const QPointF& p3, uchar a3) {
        emitTri(p0.x(), p0.y(), a0, p1.x(), p1.y(), a1, p2.x(), p2.y(), a2);
        emitTri(p0.x(), p0.y(), a0, p2.x(), p2.y(), a2, p3.x(), p3.y(), a3);
    };

    if (dotOnly) {
        for (int s = 0; s < kDotSegs; ++s) {
            const qreal a0 = 2.0 * M_PI * (static_cast<qreal>(s) / kDotSegs);
            const qreal a1 = 2.0 * M_PI * (static_cast<qreal>(s + 1) / kDotSegs);
            const QPointF d0(std::cos(a0), std::sin(a0));
            const QPointF d1(std::cos(a1), std::sin(a1));
            const QPointF i0 = dotCenter + d0 * innerHW;
            const QPointF i1 = dotCenter + d1 * innerHW;
            const QPointF o0 = dotCenter + d0 * outerHW;
            const QPointF o1 = dotCenter + d1 * outerHW;
            emitTri(dotCenter.x(), dotCenter.y(), ca, i0.x(), i0.y(), ca, i1.x(), i1.y(), ca);
            emitQuad(i0, ca, i1, ca, o1, 0, o0, 0);
        }
        node->markDirty(QSGNode::DirtyGeometry);
        return node;
    }

    auto computeNormal = [&](int idx) -> QPointF {
        const QPointF p0 = centerPts[static_cast<size_t>(std::max(0, idx - 1))];
        const QPointF p1 = centerPts[static_cast<size_t>(std::min(n - 1, idx + 1))];
        const qreal dx = p1.x() - p0.x();
        const qreal dy = p1.y() - p0.y();
        const qreal l = std::hypot(dx, dy);
        if (l < 1e-6)
            return QPointF(0.0, 1.0);
        return QPointF(-dy / l, dx / l);
    };

    std::vector<QPointF> normals(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        normals[static_cast<size_t>(i)] = computeNormal(i);

    // Main ribbon body: solid core + both outer 1px AA feather strips
    for (int i = 0; i < n - 1; ++i) {
        const QPointF c0 = centerPts[static_cast<size_t>(i)];
        const QPointF c1 = centerPts[static_cast<size_t>(i + 1)];
        const QPointF n0 = normals[static_cast<size_t>(i)];
        const QPointF n1 = normals[static_cast<size_t>(i + 1)];

        const QPointF p0PosIn = c0 + n0 * innerHW;
        const QPointF p0NegIn = c0 - n0 * innerHW;
        const QPointF p1PosIn = c1 + n1 * innerHW;
        const QPointF p1NegIn = c1 - n1 * innerHW;

        const QPointF p0PosOut = c0 + n0 * outerHW;
        const QPointF p0NegOut = c0 - n0 * outerHW;
        const QPointF p1PosOut = c1 + n1 * outerHW;
        const QPointF p1NegOut = c1 - n1 * outerHW;

        emitQuad(p0PosIn, ca, p1PosIn, ca, p1NegIn, ca, p0NegIn, ca);
        emitQuad(p0PosIn, ca, p1PosIn, ca, p1PosOut, 0, p0PosOut, 0);
        emitQuad(p0NegIn, ca, p1NegIn, ca, p1NegOut, 0, p0NegOut, 0);
    }

    auto emitCap = [&](const QPointF& c, const QPointF& nrm, const QPointF& tanDir) {
        for (int s = 0; s < kCapSegs; ++s) {
            const qreal a0 = M_PI * (static_cast<qreal>(s) / kCapSegs);
            const qreal a1 = M_PI * (static_cast<qreal>(s + 1) / kCapSegs);
            const QPointF d0 = nrm * std::cos(a0) + tanDir * std::sin(a0);
            const QPointF d1 = nrm * std::cos(a1) + tanDir * std::sin(a1);
            const QPointF i0 = c + d0 * innerHW;
            const QPointF i1 = c + d1 * innerHW;
            const QPointF o0 = c + d0 * outerHW;
            const QPointF o1 = c + d1 * outerHW;
            emitTri(c.x(), c.y(), ca, i0.x(), i0.y(), ca, i1.x(), i1.y(), ca);
            emitQuad(i0, ca, i1, ca, o1, 0, o0, 0);
        }
    };

    // Start cap points backward along tangent (T = (n.y, -n.x) since n = (-dy, dx))
    {
        const QPointF n0 = normals[0];
        const QPointF backTan(-n0.y(), n0.x());
        emitCap(centerPts[0], n0, backTan);
    }

    // End cap points forward along tangent
    {
        const QPointF nLast = normals[static_cast<size_t>(n - 1)];
        const QPointF fwdTan(nLast.y(), -nLast.x());
        emitCap(centerPts[static_cast<size_t>(n - 1)], nLast, fwdTan);
    }

    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

} // namespace nest::ui
