#include "transitions/goprrotatetransition.h"
#include "goprgeometrybuffer.h"

//-------------------------------------------------------------------------------------------------
GoPrRotateTransition::GoPrRotateTransition(GoPrGeometryBuffer *from, GoPrGeometryBuffer *to, GoPrTransition::Direction d)
 : GoPrTransition(from,to,d)
{
}

//-------------------------------------------------------------------------------------------------
void GoPrRotateTransition::render(const QMatrix4x4 &modelView)
{
    Q_ASSERT(toBuffer());

    QMatrix4x4 toView;
    if (fromBuffer()) {
        toView = modelView;
        toView.rotate(normDirection()*(-180)*animationState(),0,1,0);
        fromBuffer()->render(toView, fromBuffer() == toBuffer());
    }

    toView = modelView;
    toView.rotate(normDirection()*((180) - (180 * animationState())),0,1,0);
    toBuffer()->render(toView);
}
