#include "goprgeometrybuffer.h"
#include "streams/goprimagestream.h"
#include <libqtr3d/qtr3dwidget.h>
#include <libqtr3d/qtr3dmesh.h>
#include <libqtr3d/qtr3dgeometrystate.h>

GoPrGeometryBuffer::GoPrGeometryBuffer(Qtr3dWidget &viewer)
    : mViewer(viewer)
    , mMesh(nullptr)
    , mState(nullptr)
{
}

//-------------------------------------------------------------------------------------------------
GoPrGeometryBuffer::~GoPrGeometryBuffer()
{
    if (mStream) {
        mStream->stop();
        delete mStream;
    }
    delete mMesh;
}

//-------------------------------------------------------------------------------------------------
void GoPrGeometryBuffer::init(const QImage &slide, Qtr3d::AlphaMode alphaMode)
{
    if (slide.isNull())
        return;
    mRatio = float(slide.width()) / slide.height();
    // libqtr3d samples neighbouring texels itself. Automatic mip selection
    // produced a coloured grid across solid areas on downscaled slides.
    auto *texture = new Qtr3dTexture(slide.mirrored(), Qtr3dTexture::DontGenerateMipMaps);
    texture->setMinMagFilters(Qtr3dTexture::Linear, Qtr3dTexture::Linear);
    texture->setWrapMode(Qtr3dTexture::ClampToEdge);
    if (mMesh) {
        mMesh->material().setAlphaMode(alphaMode);
        mMesh->setTexture(texture, true);
        return;
    }

    // endMesh selects the textured pipeline only if the first frame is already bound.
    mMesh = mViewer.createMesh();
    mMesh->setTexture(texture, true);
    // Explicit UVs keep text upright with libqtr3d's vertically flipped texture upload.
    const QVector3D normal(0, 0, 1);
    mMesh->startMesh(Qtr3d::Triangle, Qtr3d::CounterClockWise);
    mMesh->addVertex({1, 1, 0}, normal, 1, 1);
    mMesh->addVertex({-1, 1, 0}, normal, 0, 1);
    mMesh->addVertex({-1, -1, 0}, normal, 0, 0);
    mMesh->addVertex({1, 1, 0}, normal, 1, 1);
    mMesh->addVertex({-1, -1, 0}, normal, 0, 0);
    mMesh->addVertex({1, -1, 0}, normal, 1, 0);
    mMesh->endMesh();
    mMesh->material().setAlphaMode(alphaMode);
    mState = mViewer.createState(mMesh);
    // Queued slides must remain invisible until their transition starts.
    mState->setEnabled(false);
}

//-------------------------------------------------------------------------------------------------
void GoPrGeometryBuffer::init(GoPrImageStream *stream)
{
    mStream = stream;
    // Keep only the newest frame until the viewer has a current graphics context.
    connect(stream, &GoPrImageStream::frame, this, [this](const QImage &frame) {
        mPendingFrame = frame;
    });
    stream->init();
}

//-------------------------------------------------------------------------------------------------
bool GoPrGeometryBuffer::animate()
{
    if (mPendingFrame.isNull())
        return false;
    init(mPendingFrame);
    mPendingFrame = QImage();
    return true;
}

//-------------------------------------------------------------------------------------------------
void GoPrGeometryBuffer::render(QMatrix4x4 view, bool preview)
{
    if (!mMesh)
        return;
    // F5-F7 preview a transition with two instances of the same slide.
    if (preview && !mPreview)
        mPreview = mViewer.createState(mMesh);
    auto *state = preview ? mPreview : mState;
    view.scale(mRatio, 1, 1);
    state->setModelView(view);
    state->setEnabled(true);
}

//-------------------------------------------------------------------------------------------------
void GoPrGeometryBuffer::endPreview()
{
    if (mPreview)
        mPreview->setEnabled(false);
}
