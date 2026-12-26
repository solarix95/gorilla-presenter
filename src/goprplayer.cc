#include "goprabstractrenderer.h"
#include "goprpresentation.h"
#include "goprplayer.h"
#include "streams/goprimagestream.h"
#include "goprfilesource.h"

//-------------------------------------------------------------------------------------------------
GoPrPlayer::GoPrPlayer()
    : mCurrentPresentation(-1), mRenderer(NULL)
{
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::setRenderer(GoPrAbstractRenderer *renderer)
{
    Q_ASSERT(!mRenderer);
    mRenderer = renderer;
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::addPresentation(GoPrPresentation *prs)
{
    emit aboutToInsertPresentation(mPresentationStack.count());
    mPresentationStack << prs;
    connect(prs, SIGNAL(currentChanged(GoPrPresentation*,int,int)), this, SLOT(currentSlideChanged(GoPrPresentation*,int,int)));
    connect(prs, SIGNAL(currentChanged(GoPrPresentation*,int,int)), this, SIGNAL(currentSlideChanged()));
    connect(prs, &GoPrPresentation::changed, this, [this, prs]() {
        if (prs == presentation() && !mCamera)
            renderCurrentSlide(0);
        emit currentSlideChanged();
    });
    emit presentationInserted();

    if (mPresentationStack.count() == 1) {
        mCurrentPresentation = mPresentationStack.count()-1;
        init();
    }
}

//-------------------------------------------------------------------------------------------------
bool GoPrPlayer::setCurrent(int index)
{
    if (mCamera || index < 0 || index >= mPresentationStack.count())
        return false;
    if (mCurrentPresentation == index)
        return false;
    mCurrentPresentation = index;
    emit currentPresentationChanged();
    applyCurrentSlide(0);
    return true;
}

//-------------------------------------------------------------------------------------------------
int GoPrPlayer::current() const
{
    return mCurrentPresentation;
}

//-------------------------------------------------------------------------------------------------
int GoPrPlayer::count() const
{
    return mPresentationStack.count();
}

//-------------------------------------------------------------------------------------------------
GoPrPresentation *GoPrPlayer::presentation(int index) const
{
    if (index < 0)
        index = mCurrentPresentation;
    if (index < 0)
        return NULL;
    if (mPresentationStack.isEmpty())
        return NULL;
    Q_ASSERT(index < mPresentationStack.count());
    return mPresentationStack.at(index);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::init()
{
    if (mPresentationStack.isEmpty())
        return;

    mCurrentPresentation = 0;
    applyCurrentSlide(1);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::showCamera(int index)
{
    stopCamera();
    auto *stream = GoPrImageStream::create(QString(":%1").arg(index));
    if (!stream) {
        showPresentation();
        emit cameraFailed(tr("Camera support requires OpenCV."));
        return;
    }

    // Keep the current slide on screen while the selected device opens.
    mCamera = stream;
    stream->setParent(this);
    connect(stream, &GoPrImageStream::ready, this, [this, stream]() {
        // The geometry buffer takes ownership once a real frame is available.
        stream->setParent(nullptr);
        mCameraVisible = true;
        emit slideTo(stream);
        emit cameraReady();
    });
    connect(stream, &GoPrImageStream::failed, this, [this](const QString &message) {
        showPresentation();
        emit cameraFailed(message);
    });
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::stopCamera()
{
    if (!mCamera)
        return;
    disconnect(mCamera, nullptr, this, nullptr);
    // Freeze the last texture for the outgoing transition, but release the device now.
    mCamera->stop();
    if (mCamera->parent() == this)
        mCamera->deleteLater();
    mCamera.clear();
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::showPresentation()
{
    stopCamera();
    if (mCameraVisible) {
        mCameraVisible = false;
        applyCurrentSlide(0);
    }
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::nextPresentation()
{
    setCurrent(mCurrentPresentation + 1);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::prevPresentation()
{
    setCurrent(mCurrentPresentation - 1);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::nextSlide()
{
    applyCurrentSlide(1);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::prevSlide()
{
    applyCurrentSlide(-1);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::currentSlideChanged(GoPrPresentation *p, int fromIndex, int toIndex)
{
    if (mCamera || p != presentation())
        return;
    renderCurrentSlide(toIndex > fromIndex ? 1 : -1);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::renderCurrentSlide(int direction)
{
    emit playbackMessage({});
    const QString source = currentStream();
    auto *stream = source.isEmpty() ? nullptr : GoPrImageStream::create(source);
    mSlideStream = stream;
    if (stream) {
        connect(stream, &GoPrImageStream::failed, this, [this, stream](const QString &error) {
            // A previous stream may still be visible during the outgoing transition.
            if (mSlideStream != stream || mCamera)
                return;
            emit slideTo(mRenderer->render(*presentation(), presentation()->currentSlide()));
            emit playbackMessage(tr("%1, slide %2: %3").arg(presentation()->title())
                                 .arg(presentation()->currentSlide() + 1).arg(error));
        });
        if (direction >= 0)
            emit slideTo(stream);
        else
            emit slideFrom(stream);
    } else {
        if (!source.isEmpty())
            emit playbackMessage(tr("Stream playback requires OpenCV."));
        const QImage image = mRenderer->render(*presentation(), presentation()->currentSlide());
        if (direction >= 0)
            emit slideTo(image);
        else
            emit slideFrom(image);
    }
    QColor defaultColor = presentation()->attribute("clearcolor", QColor(Qt::white));
    QColor slideColor   = presentation()->slideColor(presentation()->currentSlide(), "clearcolor", defaultColor);
    emit requestBackground(slideColor);
}

//-------------------------------------------------------------------------------------------------
void GoPrPlayer::applyCurrentSlide(int direction)
{
    if (mCamera || !mRenderer || !presentation())
        return;

    if (direction == 0 && presentation()->currentSlide() < 0)
        presentation()->setCurrentSlide(0);
    else if (direction == 0)
        renderCurrentSlide(0);
    else
        direction > 0 ? presentation()->nextSlide() : presentation()->prevSlide();
}

//-------------------------------------------------------------------------------------------------
QString GoPrPlayer::currentStream() const
{
    QString stream = GoPrImageStream::source(presentation()->slideString(presentation()->currentSlide(),"background","").toString());

    // maybe a local file?
    QString localFile = GoPrFileSource::findFile(stream,presentation()->url());

    return localFile.isEmpty() ? stream : localFile;
}


