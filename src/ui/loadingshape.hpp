#pragma once

#include <qcolor.h>
#include <qqmlintegration.h>
#include <qquickpainteditem.h>

namespace nest::ui {

class LoadingShape : public QQuickPaintedItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(LoadingShape)

    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged FINAL)
    Q_PROPERTY(ShapeType fromShape READ fromShape WRITE setFromShape NOTIFY fromShapeChanged FINAL)
    Q_PROPERTY(ShapeType toShape READ toShape WRITE setToShape NOTIFY toShapeChanged FINAL)
    Q_PROPERTY(qreal morphProgress READ morphProgress WRITE setMorphProgress NOTIFY morphProgressChanged FINAL)

public:
    enum ShapeType {
        SoftBurst = 0,
        Cookie9Sided,
        Pentagon,
        Pill,
        Sunny,
        Cookie4Sided,
        Oval,
    };
    Q_ENUM(ShapeType)

    explicit LoadingShape(QQuickItem* parent = nullptr);

    [[nodiscard]] QColor color() const { return m_color; }
    void setColor(const QColor& c);

    [[nodiscard]] ShapeType fromShape() const { return m_fromShape; }
    void setFromShape(ShapeType s);

    [[nodiscard]] ShapeType toShape() const { return m_toShape; }
    void setToShape(ShapeType s);

    [[nodiscard]] qreal morphProgress() const { return m_morphProgress; }
    void setMorphProgress(qreal p);

    void paint(QPainter* painter) override;

signals:
    void colorChanged();
    void fromShapeChanged();
    void toShapeChanged();
    void morphProgressChanged();

private:
    QColor m_color = QColor(240, 180, 120);
    ShapeType m_fromShape = SoftBurst;
    ShapeType m_toShape = Cookie9Sided;
    qreal m_morphProgress = 0.0;
};

} // namespace nest::ui
