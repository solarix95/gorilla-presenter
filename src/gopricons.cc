#include "gopricons.h"
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <initializer_list>

namespace {
QPolygon polygon(std::initializer_list<QPoint> points)
{
    QPolygon result;
    result.reserve(int(points.size()));
    for (const auto &point : points)
        result.append(point);
    return result;
}

// Draw on a common 24-unit grid so the controls scale without a platform icon theme.
class ControlIcon : public QIconEngine
{
public:
    explicit ControlIcon(GoPrIcons::Symbol symbol) : mSymbol(symbol) {}

    QIconEngine *clone() const override { return new ControlIcon(mSymbol); }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        // The default engine may paint into an uninitialised opaque pixmap.
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, result.rect(), mode, state);
        painter.end();
        return result;
    }

    void paint(QPainter *p, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        using namespace GoPrIcons;
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const auto colour = QApplication::palette().color(group, QPalette::ButtonText);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(rect.topLeft());
        p->scale(rect.width() / 24.0, rect.height() / 24.0);
        p->setPen(QPen(colour, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        switch (mSymbol) {
        case Previous:
        case Next:
            if (mSymbol == Previous) {
                p->translate(24, 0);
                p->scale(-1, 1);
            }
            p->drawLine(3, 12, 21, 12);
            p->drawPolyline(polygon({{13, 4}, {21, 12}, {13, 20}}));
            break;
        case Add:
        case Remove:
            p->drawLine(4, 12, 20, 12);
            if (mSymbol == Add)
                p->drawLine(12, 4, 12, 20);
            break;
        case Preview: {
            QPainterPath eye;
            eye.moveTo(2, 12);
            eye.cubicTo(7, 3, 17, 3, 22, 12);
            eye.cubicTo(17, 21, 7, 21, 2, 12);
            p->drawPath(eye);
            p->drawEllipse(QPoint(12, 12), 3, 3);
            break;
        }
        case Pause:
            p->fillRect(5, 4, 5, 16, colour);
            p->fillRect(14, 4, 5, 16, colour);
            break;
        case Resume:
            p->setBrush(colour);
            p->drawPolygon(polygon({{6, 4}, {20, 12}, {6, 20}}));
            break;
        case SaveAs:
            p->drawPolyline(polygon({{10, 21}, {3, 21}, {3, 3}, {16, 3}, {20, 7}, {20, 9}}));
            p->drawPolyline(polygon({{7, 3}, {7, 9}, {15, 9}, {15, 3}}));
            p->drawPolygon(polygon({{12, 21}, {13, 17}, {19, 11}, {22, 14}, {16, 20}}));
            break;
        case Alarm:
            p->drawEllipse(QPoint(12, 13), 8, 8);
            p->drawPolyline(polygon({{12, 8}, {12, 13}, {15, 15}}));
            p->drawLine(2, 6, 6, 2);
            p->drawLine(18, 2, 22, 6);
            p->drawLine(6, 19, 4, 21);
            p->drawLine(18, 19, 20, 21);
            break;
        case Reset:
            p->drawArc(QRectF(4, 4, 16, 16), -155 * 16, 310 * 16);
            p->drawPolyline(polygon({{3, 3}, {3, 9}, {9, 9}}));
            break;
        }
        p->restore();
    }

private:
    GoPrIcons::Symbol mSymbol;
};
}

//-------------------------------------------------------------------------------------------------
void GoPrIcons::apply(QPushButton *button, Symbol symbol, const QString &label)
{
    button->setText({});
    button->setToolTip(label);
    button->setAccessibleName(label);
    button->setIcon(QIcon(new ControlIcon(symbol)));
    // Match the existing 21 px controller toolbar icons.
    button->setIconSize(QSize(21, 21));
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}
