#include <libqtr3d/qtr3dassets.h>
#include <libqtr3d/qtr3dcamera.h>
#include <libqtr3d/qtr3dmesh.h>
#include <libqtr3d/qtr3dgeometrystate.h>
#include <QIcon>
#include <QLabel>
#include <QJsonArray>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

class AnnotationOverlay : public QWidget
{
public:
    explicit AnnotationOverlay(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setMouseTracking(true);
    }

    void setActive(bool active)
    {
        mActive = active;
        setAttribute(Qt::WA_TransparentForMouseEvents, !active);
        update();
    }
    void clear()
    {
        mPaths.clear();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPen pen(QColor(255, 215, 0, 230), 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(pen);
        for (const QPainterPath &path : mPaths)
            painter.drawPath(path);
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (!mActive || event->button() != Qt::LeftButton)
            return;
        mPaths.append(QPainterPath(event->pos()));
        update();
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (!mActive || !(event->buttons() & Qt::LeftButton) || mPaths.isEmpty())
            return;
        mPaths.last().lineTo(event->pos());
        update();
    }

private:
    bool mActive = false;
    QVector<QPainterPath> mPaths;
};
#include "gopropenglviewer.h"
#include "transitions/goprslidetransition.h"
#include "transitions/goprcubetransition.h"
#include "transitions/goprrotatetransition.h"

//-------------------------------------------------------------------------------------------------
GoPrOpenglViewer::GoPrOpenglViewer()
    : mLogoAnimation(*this)
    , mTransitionType(Cube)
{
    setWindowIcon(QIcon(":resources/icons8-gorilla-50.png"));
    setWindowTitle("Gorilla Projector");
    setMouseTracking(true);
    mLaserPointer = new QLabel(this);
    mLaserPointer->setObjectName("laserPointer");
    mLaserPointer->setFixedSize(24, 24);
    mLaserPointer->setStyleSheet(QStringLiteral(
        "background: rgba(230, 25, 25, 220); border: 2px solid white; border-radius: 12px;"));
    mLaserPointer->setAttribute(Qt::WA_TransparentForMouseEvents);
    mLaserPointer->hide();
    mAnnotations = new AnnotationOverlay(this);
    mAnnotations->setObjectName("annotationOverlay");
    mAnnotations->setGeometry(rect());
    mAnnotations->setEnabled(false);
    mAnnotations->raise();
    // Keep the original framing and park the slide behind the camera for breaks.
    constexpr float presentationZ = -7.0f;
    constexpr float parkedZ = 1.0f;
    mPosZ[0] = mCurrentZ = presentationZ;
    mPosZ[1] = parkedZ;
    mPosIndex = 0;

    mCurrentColor = mTargetColor = Qt::white;
    QTimer *t = new QTimer(this);
    connect(t, SIGNAL(timeout()), this, SLOT(animate()));
    connect(this, &Qtr3dWidget::initialized, this, [this, t]() {
        // Match the original vertical field of view.
        constexpr float fieldOfView = 30.0f;
        camera()->setFov(fieldOfView);
        camera()->lookAt({0, 0, -1}, {0, 1, 0});
        setShader(mPhong);
        emit viewerReady();
        t->start(AnimationTickMs);
    });
}

//-------------------------------------------------------------------------------------------------
GoPrOpenglViewer::~GoPrOpenglViewer()
{
    // Mesh destruction releases textures and vertex buffers in the viewer context.
    makeCurrent();
    mLogoAnimation.clear();
    if (!mTransitions.isEmpty()) {
        auto *last = mTransitions.last()->currentBuffer();
        while (!mTransitions.isEmpty())
            delete mTransitions.takeFirst()->destroy();
        delete last;
    }
    doneCurrent();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::preparePainting()
{
    const bool customBackground = mPosIndex && mBreakColor.isValid();
    const QColor background = customBackground ? mBreakColor : mCurrentColor;
    assets()->environment().setClearColor(background);
    if (mPosIndex && mTransitions.isEmpty())
        drawPreviewBackground(background);
    QMatrix4x4 view;
    view.translate(0, 0, mCurrentZ);
    mLogoAnimation.render(view);
    if (!mTransitions.isEmpty())
        mTransitions.first()->render(view);
    Qtr3dWidget::preparePainting();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::drawPreviewBackground(const QColor &color)
{
    // The preview has no slide. Give transparent logos an opaque textured
    // pass first, as a blend-only scene loses its program after the first frame.
    if (!mBackdrop)
        mBackdrop = createMesh();
    if (mBackdropColor != color) {
        QImage pixel(1, 1, QImage::Format_RGB32);
        pixel.fill(color);
        mBackdrop->setTexture(pixel);
        mBackdropColor = color;
    }
    if (!mBackdropState) {
        mBackdrop->startMesh(Qtr3d::Triangle, Qtr3d::CounterClockWise);
        mBackdrop->addQuad({1, 1, 0}, {-1, 1, 0}, {-1, -1, 0}, {1, -1, 0});
        mBackdrop->endMesh();
        mBackdrop->setRenderOption(Qtr3d::BackgroundOption);
        mBackdropState = createState(mBackdrop, Qtr3d::NoLighting);
    }
    // At unit distance, the inverse projection scales span the viewport.
    // BackgroundOption keeps the quad behind every logo, regardless of depth.
    const auto projection = camera()->projection();
    QMatrix4x4 view;
    view.translate(0, 0, -1);
    view.scale(1 / projection(0, 0), 1 / projection(1, 1), 1);
    mBackdropState->setModelView(view);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::wheelEvent(QWheelEvent *e)
{
    // Qt reports wheel angles in eighths of a degree, normally 15 degrees per step.
    constexpr float unitsPerStep = 15 * 8;
    mPosZ[0] += e->angleDelta().y() / unitsPerStep;
}

void GoPrOpenglViewer::mouseMoveEvent(QMouseEvent *e)
{
    if (mLaserPointer && mLaserPointer->isVisible())
        mLaserPointer->move(e->pos() - QPoint(mLaserPointer->width() / 2, mLaserPointer->height() / 2));
    Qtr3dWidget::mouseMoveEvent(e);
}

void GoPrOpenglViewer::resizeEvent(QResizeEvent *event)
{
    Qtr3dWidget::resizeEvent(event);
    if (mAnnotations)
        mAnnotations->setGeometry(rect());
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::keyPressEvent(QKeyEvent *e)
{
    /*
      PowerPoint ( + Logitech Presenter)
         F5:       Run
         Esc:      Leave full screen
         Period:   black out
         PageDown: next
         PageUp  : previous
    */
    switch (e->key()) {
    case Qt::Key_Period: setPaused(!mPosIndex); break;
    case Qt::Key_F5:     setTransition(Cube); break;
    case Qt::Key_F6:     setTransition(Rotate); break;
    case Qt::Key_F7:     setTransition(Slide); break;
    case Qt::Key_F11:    setWindowState(windowState() ^ Qt::WindowFullScreen); break;
    case Qt::Key_Escape:
        if (isFullScreen())
            setWindowState(windowState() & ~Qt::WindowFullScreen);
        break;
    case Qt::Key_S:      setShader(!mPhong); break;
    case Qt::Key_L:      setLaserPointerVisible(!mLaserPointer->isVisible()); break;
    case Qt::Key_A:      setAnnotationMode(!mAnnotations->isEnabled()); break;
    case Qt::Key_E:      if (mAnnotations->isEnabled()) mAnnotations->clear(); break;
    }

    // Keep projector controls available during a break, but freeze the return position.
    if (mPosIndex)
        return;
    switch (e->key()) {
    case Qt::Key_PageDown:
    case Qt::Key_Right:  emit requestNextSlide();     break;
    case Qt::Key_PageUp:
    case Qt::Key_Left:   emit requestPreviousSlide(); break;
    case Qt::Key_Up:     emit requestNextPresentation();     break;
    case Qt::Key_Down:   emit requestPreviousPresentation(); break;
    }
}

void GoPrOpenglViewer::setLaserPointerVisible(bool visible)
{
    if (!mLaserPointer)
        return;
    mLaserPointer->setVisible(visible);
    if (visible)
        mLaserPointer->raise();
}

void GoPrOpenglViewer::setAnnotationMode(bool enabled)
{
    if (!mAnnotations)
        return;
    mAnnotations->setEnabled(enabled);
    mAnnotations->setActive(enabled);
    if (enabled)
        mAnnotations->raise();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::toSlide(const QImage &image)
{
    if (mAnnotations) mAnnotations->clear();
    createTransition(image,GoPrTransition::Left);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::fromSlide(const QImage &image)
{
    if (mAnnotations) mAnnotations->clear();
    createTransition(image,GoPrTransition::Right);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::toStream(GoPrImageStream *stream)
{
    createTransition(stream,GoPrTransition::Left);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::fromStream(GoPrImageStream *stream)
{
    createTransition(stream,GoPrTransition::Right);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::showLiveImage(const QString &fname)
{
    createTransition(QImage(fname),GoPrTransition::Right);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::toColor(QColor background)
{
    mTargetColor = background;
    if (mTransitions.isEmpty())
        mCurrentColor = background;
    emit slideColorChanged(background);
    update();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::setShader(int index)
{
    mPhong = index != 0;
    setDefaultLighting(mPhong ? Qtr3d::PhongLighting : Qtr3d::NoLighting);
    update();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::setTransition(int transitionType)
{
    if (transitionType != Cube && transitionType != Rotate && transitionType != Slide)
        return;

    if (mTransitionType != transitionType) {
        mTransitionType = static_cast<Transition>(transitionType);
        emit transitionChanged(transitionType);
    }
    // Repeating a shortcut previews the current effect on the same slide.
    createTransition();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::setPaused(bool paused)
{
    if (mPosIndex == int(paused))
        return;
    mPosIndex = int(paused);
    // The controller preview has no slide to move past the camera.
    if (mTransitions.isEmpty())
        mCurrentZ = mPosZ[mPosIndex];
    emit pausedChanged(paused);
    update();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::setBreakScreen(const QJsonArray &logos, const QColor &background)
{
    mBreakColor = background;
    // Replacing the source must also release the previous meshes and streams.
    makeCurrent();
    mLogoAnimation.clear();
    mLogoAnimation.fromVariant(QJsonObject{{"logos", logos}}.toVariantMap());
    update();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::animate()
{
    makeCurrent();
    if (mCurrentZ != mPosZ[mPosIndex]) {
        mCurrentZ += (mPosZ[mPosIndex]-mCurrentZ)/10.0;
        update();
    }

    if (mLogoAnimation.animate())
        update();

    if (!mTransitions.isEmpty() && mCurrentColor != mTargetColor) {
        mCurrentColor.setRedF(mCurrentColor.redF() + (mTargetColor.redF()-mCurrentColor.redF())*mTransitions.first()->animationState());
        mCurrentColor.setGreenF(mCurrentColor.greenF() + (mTargetColor.greenF()-mCurrentColor.greenF())*mTransitions.first()->animationState());
        mCurrentColor.setBlueF(mCurrentColor.blueF() + (mTargetColor.blueF()-mCurrentColor.blueF())*mTransitions.first()->animationState());

        // stop animation
        if ( (abs(mCurrentColor.red()-mTargetColor.red()) <= 1) &&
             (abs(mCurrentColor.green()-mTargetColor.green()) <= 1) &&
             (abs(mCurrentColor.blue()-mTargetColor.blue()) <= 1))
            mCurrentColor = mTargetColor;
        update();
    }

    if (mTransitions.isEmpty())
        return;

    if (mTransitions.first()->animate())
        update();
    // A continuous stream can change on every tick, even after the transition ends.
    cleanupTransitions();
    if (mTransitioning && mTransitions.last()->animationState() >= 1.0f) {
        mTransitioning = false;
        emit transitioningChanged(false);
    }
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::createTransition(const QImage &image, GoPrTransition::Direction d)
{
    makeCurrent();

    GoPrGeometryBuffer *currentBuffer = mTransitions.isEmpty() ? NULL : mTransitions.last()->currentBuffer();
    GoPrGeometryBuffer *nextBuffer    = new GoPrGeometryBuffer(*this);
    nextBuffer->init(image);

    createTransition(currentBuffer,nextBuffer, d);
    cleanupTransitions();

    update();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::createTransition(GoPrImageStream *stream, GoPrTransition::Direction d)
{
    makeCurrent();

    GoPrGeometryBuffer *currentBuffer = mTransitions.isEmpty() ? NULL : mTransitions.last()->currentBuffer();
    GoPrGeometryBuffer *nextBuffer    = new GoPrGeometryBuffer(*this);
    nextBuffer->init(stream);

    createTransition(currentBuffer,nextBuffer, d);
    cleanupTransitions();

    update();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::createTransition(GoPrGeometryBuffer *fromBuffer, GoPrGeometryBuffer *toBuffer, GoPrTransition::Direction d)
{
    GoPrTransition *t = NULL;
    switch (mTransitionType) {
    case Cube:   t = new GoPrCubeTransition(fromBuffer,toBuffer,d); break;
    case Rotate: t = new GoPrRotateTransition(fromBuffer,toBuffer,d); break;
    case Slide:  t = new GoPrSlideTransition(fromBuffer,toBuffer,d); break;
    }

    Q_ASSERT(t);
    t->setDuration(mDurationMs);
    mTransitions << t;
    if (!mTransitioning) {
        mTransitioning = true;
        emit transitioningChanged(true);
    }
    cleanupTransitions();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::createTransition()
{
    if (mTransitions.isEmpty())
        return;
    createTransition(mTransitions.last()->currentBuffer(),mTransitions.last()->currentBuffer(),GoPrTransition::Left);
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenglViewer::cleanupTransitions()
{
    while (mTransitions.count() >= 2 && (mTransitions.first()->animationState() >= 1.0f)) {
        makeCurrent();
        delete mTransitions.takeFirst()->destroy();
        update();
    }
}
