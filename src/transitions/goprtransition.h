#ifndef GOPRTRANSITION_H
#define GOPRTRANSITION_H

#include <QList>
#include <QElapsedTimer>
#include <QMatrix4x4>

class GoPrGeometryBuffer;

class GoPrTransition
{
public:
    enum Direction {
        Left,
        Right
    };

    GoPrTransition(GoPrGeometryBuffer *from, GoPrGeometryBuffer *to, Direction d);
    virtual ~GoPrTransition();

    virtual void render(const QMatrix4x4 &modelView) = 0;
    virtual bool animate();
    virtual GoPrTransition *destroy();

    GoPrGeometryBuffer *currentBuffer();
    // Approximate the original 30 ticks at 10 ms each.
    static constexpr int DefaultDurationMs = 300;
    void setDuration(int ms) { mDurationMs = ms; }
    float animationState() const { return mAnimationState; }

protected:
    virtual void process(float state);


    inline GoPrGeometryBuffer *fromBuffer() const { return mFrom; }
    inline GoPrGeometryBuffer *toBuffer()   const { return mTo;   }
    inline Direction           direction()  const { return mDirection; }
    inline float               normDirection()  const { return mDirection == Left ? 1.0f : -1.0f; }

private:
    GoPrGeometryBuffer *mFrom;
    GoPrGeometryBuffer *mTo;
    Direction           mDirection;
    float               mAnimationState = 0;
    int                 mDurationMs = DefaultDurationMs;
    QElapsedTimer       mClock;

};

typedef QList<GoPrTransition*> GoPrTransitions;

#endif // GOPRTRANSITION_H
