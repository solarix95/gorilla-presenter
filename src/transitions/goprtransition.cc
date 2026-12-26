#include "goprgeometrybuffer.h"
#include "transitions/goprtransition.h"


//-------------------------------------------------------------------------------------------------
GoPrTransition::GoPrTransition(GoPrGeometryBuffer *from, GoPrGeometryBuffer *to, GoPrTransition::Direction d)
 : mFrom(from), mTo(to), mDirection(d)
{
}

//-------------------------------------------------------------------------------------------------
GoPrTransition::~GoPrTransition()
{
}

//-------------------------------------------------------------------------------------------------
bool GoPrTransition::animate()
{
    bool fromChanged = fromBuffer() ? fromBuffer()->animate() : false;
    bool toChanged   = toBuffer()   ? toBuffer()->animate() : false;

    if (mAnimationState >= 1.0f) {
        // Retained geometry needs one repaint after the outgoing instance disappears.
        const bool hadOutgoingSlide = mFrom != nullptr;
        destroy();
        return hadOutgoingSlide || fromChanged || toChanged;
    }

    // Queued transitions start when they reach the front, irrespective of frame rate.
    if (!mClock.isValid())
        mClock.start();
    const float t = mDurationMs > 0 ? qMin(1.0f, float(mClock.elapsed()) / mDurationMs) : 1.0f;
    // Smoothstep eases both ends without overshooting the final rotation.
    mAnimationState = t * t * (3 - 2 * t);

    process(animationState());
    return true;
}

//-------------------------------------------------------------------------------------------------
GoPrTransition *GoPrTransition::destroy()
{
    if (mFrom == mTo)
        mTo->endPreview();
    else
        delete mFrom;
    mFrom = nullptr;
    return this;
}

//-------------------------------------------------------------------------------------------------
GoPrGeometryBuffer *GoPrTransition::currentBuffer()
{
    return mTo;
}

//-------------------------------------------------------------------------------------------------
void GoPrTransition::process(float /*state*/)
{
}
