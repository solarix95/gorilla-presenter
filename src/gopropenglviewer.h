#ifndef GOPROPENGLPLAYER_H
#define GOPROPENGLPLAYER_H

#include <libqtr3d/qtr3dwidget.h>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QTimer>
#include <QColor>
#include "goprgeometrybuffer.h"
#include "goprlogoanimation.h"
#include "transitions/goprtransition.h"

class GoPrImageStream;
class QLabel;
class AnnotationOverlay;
class GoPrOpenglViewer : public Qtr3dWidget
{
    Q_OBJECT
public:
    GoPrOpenglViewer();
    ~GoPrOpenglViewer() override;
    QColor slideColor() const { return mTargetColor; }

    // Legacy logo JSON specifies degrees per animation tick.
    static constexpr int AnimationTickMs = 10;

    enum Transition {
        Slide,
        Cube,
        Rotate
    };

protected:
    void preparePainting() override;
    virtual void wheelEvent(QWheelEvent *);
    virtual void keyPressEvent(QKeyEvent *e);
    virtual void mouseMoveEvent(QMouseEvent *e);
    virtual void resizeEvent(QResizeEvent *e);

signals:
    void viewerReady();
    void transitioningChanged(bool active);
    void pausedChanged(bool paused);
    void slideColorChanged(const QColor &color);
    void transitionChanged(int transitionType);
    void requestNextSlide();
    void requestPreviousSlide();
    void requestNextPresentation();
    void requestPreviousPresentation();
    void requestAbort();

public slots:
    void toSlide(const QImage &image);
    void fromSlide(const QImage &image);
    void toStream(GoPrImageStream *stream);
    void fromStream(GoPrImageStream *stream);

    void showLiveImage(const QString &fname);
    void toColor(QColor background);
    void setShader(int index);
    void setTransition(int transitionType);
    void setTransitionDuration(int ms) { mDurationMs = ms; }
    void setBreakScreen(const QJsonArray &logos, const QColor &background);
    void setPaused(bool paused);

private slots:
    void animate();

private:
    void createTransition(const QImage &image, GoPrTransition::Direction d);
    void createTransition(GoPrImageStream *stream, GoPrTransition::Direction d);
    void createTransition(GoPrGeometryBuffer *fromBuffer, GoPrGeometryBuffer *toBuffer, GoPrTransition::Direction d);
    void createTransition();
    void cleanupTransitions();
    void drawPreviewBackground(const QColor &color);
    void setLaserPointerVisible(bool visible);
    void setAnnotationMode(bool enabled);

    bool                mPhong = false;
    GoPrTransitions     mTransitions;
    GoPrLogoAnimation   mLogoAnimation;

    Qtr3dMesh          *mBackdrop = nullptr;
    Qtr3dGeometryState *mBackdropState = nullptr;
    QColor              mBackdropColor;
    QColor              mBreakColor;
    QColor              mCurrentColor;
    QColor              mTargetColor;

    float               mPosZ[2]; // 0: Custom, 1: park/break
    int                 mPosIndex;
    float               mCurrentZ;
    Transition          mTransitionType;
    int                 mDurationMs = GoPrTransition::DefaultDurationMs;
    bool                mTransitioning = false;
    QLabel             *mLaserPointer = nullptr;
    AnnotationOverlay  *mAnnotations = nullptr;
};

#endif // GOPROPENGLPLAYER_H
