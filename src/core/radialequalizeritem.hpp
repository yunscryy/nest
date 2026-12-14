#pragma once

#include <qcolor.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qquickitem.h>

#include <array>

namespace nest::core {

class AudioSpectrum;

class RadialEqualizerItem : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(AudioSpectrum* spectrum READ spectrum WRITE setSpectrum NOTIFY spectrumChanged)
    Q_PROPERTY(QObject* shapeSource READ shapeSource WRITE setShapeSource NOTIFY shapeSourceChanged)
    Q_PROPERTY(qreal shapeRotation READ shapeRotation WRITE setShapeRotation NOTIFY shapeRotationChanged)
    Q_PROPERTY(qreal coverSize READ coverSize WRITE setCoverSize NOTIFY coverSizeChanged)
    Q_PROPERTY(qreal barSpacing READ barSpacing WRITE setBarSpacing NOTIFY barSpacingChanged)
    Q_PROPERTY(qreal strokeWidth READ strokeWidth WRITE setStrokeWidth NOTIFY strokeWidthChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(bool roundedCaps READ roundedCaps WRITE setRoundedCaps NOTIFY roundedCapsChanged)

public:
    explicit RadialEqualizerItem(QQuickItem* parent = nullptr);

    [[nodiscard]] AudioSpectrum* spectrum() const { return m_spectrum.data(); }
    void setSpectrum(AudioSpectrum* spectrum);

    [[nodiscard]] QObject* shapeSource() const { return m_shapeSource.data(); }
    void setShapeSource(QObject* source);

    [[nodiscard]] qreal shapeRotation() const { return m_shapeRotation; }
    void setShapeRotation(qreal rot);

    [[nodiscard]] qreal coverSize() const { return m_coverSize; }
    void setCoverSize(qreal size);

    [[nodiscard]] qreal barSpacing() const { return m_barSpacing; }
    void setBarSpacing(qreal spacing);

    [[nodiscard]] qreal strokeWidth() const { return m_strokeWidth; }
    void setStrokeWidth(qreal width);

    [[nodiscard]] QColor color() const { return m_color; }
    void setColor(const QColor& color);

    [[nodiscard]] bool roundedCaps() const { return m_roundedCaps; }
    void setRoundedCaps(bool rounded);

signals:
    void spectrumChanged();
    void shapeSourceChanged();
    void shapeRotationChanged();
    void coverSizeChanged();
    void barSpacingChanged();
    void strokeWidthChanged();
    void colorChanged();
    void roundedCapsChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    void rebuildShapeLut();
    [[nodiscard]] qreal sampleShapeDistance(qreal unrotatedDeg) const;

    QPointer<AudioSpectrum> m_spectrum;
    QPointer<QObject> m_shapeSource;
    qreal m_shapeRotation = 0.0;
    qreal m_coverSize = 0.0;
    qreal m_barSpacing = 8.0;
    qreal m_strokeWidth = 5.0;
    QColor m_color = QColor(255, 255, 255);
    bool m_roundedCaps = true;
    bool m_lutValid = false;
    qreal m_lutCoverSize = -1.0;
    std::array<qreal, 360> m_lut{};
};

} // namespace nest::core
