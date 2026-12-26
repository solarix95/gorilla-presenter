#include <QDebug>
#include "transitions/goprslidetransition.h"
#include "goprgeometrybuffer.h"

//-------------------------------------------------------------------------------------------------
GoPrSlideTransition::GoPrSlideTransition(GoPrGeometryBuffer *from, GoPrGeometryBuffer *to, GoPrTransition::Direction d)
 : GoPrTransition(from,to,d)
{

}

//-------------------------------------------------------------------------------------------------
void GoPrSlideTransition::render(const QMatrix4x4 &modelView)
{
    Q_ASSERT(toBuffer());

    int distance = 4;
    QMatrix4x4 toView;
    if (fromBuffer()) {
        toView = modelView;
        toView.translate(normDirection()*-1*distance*animationState(),0,0);
        fromBuffer()->render(toView, fromBuffer() == toBuffer());
    }

    toView = modelView;
    toView.translate(normDirection()*(distance - (distance*animationState())),0,0);
    toBuffer()->render(toView);
}
