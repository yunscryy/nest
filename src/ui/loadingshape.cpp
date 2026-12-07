#include "loadingshape.hpp"

#include <qpainter.h>
#include <qpainterpath.h>
#include <qpoint.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace nest::ui {

namespace {

constexpr int kSampleCount = 72;

QPointF sampleShapePoint(LoadingShape::ShapeType shape, qreal theta) {
    const qreal c = std::cos(theta);
    const qreal s = std::sin(theta);

    switch (shape) {
    case LoadingShape::SoftBurst: {
        const qreal r = 0.80 + 0.18 * std::cos(10.0 * theta);
        return { r * c, r * s };
    }
    case LoadingShape::Cookie9Sided: {
        const qreal r = 0.86 + 0.13 * std::cos(9.0 * theta);
        return { r * c, r * s };
    }
    case LoadingShape::Pentagon: {
        constexpr qreal n = 5.0;
        const qreal sector = (2.0 * std::numbers::pi) / n;
        const qreal a = std::fmod(theta + std::numbers::pi / 2.0 + sector * 0.5, sector) - sector * 0.5;
        const qreal rPoly = std::cos(std::numbers::pi / n) / std::max(0.45, std::cos(a));
        const qreal r = 0.84 * std::min(1.12, rPoly * 0.94 + 0.06);
        return { r * c, r * s };
    }
    case LoadingShape::Pill: {
        // Superellipse rounded capsule
        const qreal ax = std::abs(c);
        const qreal ay = std::abs(s);
        const qreal denom = std::pow(ax / 0.96, 4.0) + std::pow(ay / 0.64, 4.0);
        const qreal r = denom > 1e-6 ? std::pow(denom, -0.25) : 1.0;
        return { r * c, r * s };
    }
    case LoadingShape::Sunny: {
        const qreal r = 0.77 + 0.21 * std::cos(8.0 * theta);
        return { r * c, r * s };
    }
    case LoadingShape::Cookie4Sided: {
        const qreal r = 0.80 + 0.19 * std::cos(4.0 * theta);
        return { r * c, r * s };
    }
    case LoadingShape::Oval: {
        return { 0.94 * c, 0.78 * s };
    }
    }
    return { c, s };
}

} // namespace

LoadingShape::LoadingShape(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    setAntialiasing(true);
    setImplicitSize(38, 38);
}

void LoadingShape::setColor(const QColor& c) {
    if (m_color == c)
        return;
    m_color = c;
    emit colorChanged();
    update();
}

void LoadingShape::setFromShape(ShapeType s) {
    if (m_fromShape == s)
        return;
    m_fromShape = s;
    emit fromShapeChanged();
    update();
}

void LoadingShape::setToShape(ShapeType s) {
    if (m_toShape == s)
        return;
    m_toShape = s;
    emit toShapeChanged();
    update();
}

void LoadingShape::setMorphProgress(qreal p) {
    const qreal clamped = std::clamp(p, 0.0, 1.0);
    if (qFuzzyCompare(m_morphProgress + 1.0, clamped + 1.0))
        return;
    m_morphProgress = clamped;
    emit morphProgressChanged();
    update();
}

void LoadingShape::paint(QPainter* painter) {
    if (!painter)
        return;

    const qreal halfW = width() * 0.5;
    const qreal halfH = height() * 0.5;
    const qreal radius = std::min(halfW, halfH) * 0.92;
    if (radius <= 0.5)
        return;

    std::array<QPointF, kSampleCount> pts{};
    for (int i = 0; i < kSampleCount; ++i) {
        const qreal theta = (2.0 * std::numbers::pi * i) / kSampleCount;
        const QPointF p0 = sampleShapePoint(m_fromShape, theta);
        const QPointF p1 = sampleShapePoint(m_toShape, theta);
        const qreal nx = p0.x() + (p1.x() - p0.x()) * m_morphProgress;
        const qreal ny = p0.y() + (p1.y() - p0.y()) * m_morphProgress;
        pts[static_cast<size_t>(i)] = QPointF(halfW + nx * radius, halfH + ny * radius);
    }

    QPainterPath path;
    path.moveTo(pts[0]);
    for (int i = 0; i < kSampleCount; ++i) {
        const QPointF& pPrev = pts[static_cast<size_t>((i - 1 + kSampleCount) % kSampleCount)];
        const QPointF& pCurr = pts[static_cast<size_t>(i)];
        const QPointF& pNext = pts[static_cast<size_t>((i + 1) % kSampleCount)];
        const QPointF& pNext2 = pts[static_cast<size_t>((i + 2) % kSampleCount)];

        const QPointF c1 = pCurr + (pNext - pPrev) / 6.0;
        const QPointF c2 = pNext - (pNext2 - pCurr) / 6.0;
        path.cubicTo(c1, c2, pNext);
    }
    path.closeSubpath();

    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(m_color);
    painter->drawPath(path);
}

} // namespace nest::ui
