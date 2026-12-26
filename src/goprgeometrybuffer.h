#ifndef GOPRGEOMETRYBUFFER_H
#define GOPRGEOMETRYBUFFER_H

#include <libqtr3d/qtr3dtypes.h>
#include <QImage>
#include <QList>
#include <QObject>

class GoPrImageStream;
class Qtr3dWidget;
class Qtr3dMesh;
class Qtr3dGeometryState;
class QMatrix4x4;

class GoPrGeometryBuffer : public QObject
{
public:
    explicit GoPrGeometryBuffer(Qtr3dWidget &viewer);
    ~GoPrGeometryBuffer() override;

    void init(const QImage &slide, Qtr3d::AlphaMode alphaMode = Qtr3d::AlphaMode::Mask);
    void init(GoPrImageStream *stream);
    bool animate();
    void render(QMatrix4x4 view, bool preview = false);
    void endPreview();
    float imageRatio() const { return mRatio; }

private:
    Qtr3dWidget &mViewer;
    Qtr3dMesh *mMesh;
    Qtr3dGeometryState *mState;
    Qtr3dGeometryState *mPreview = nullptr;
    GoPrImageStream *mStream = nullptr;
    QImage mPendingFrame;
    float mRatio = 1.0f;
};

typedef QList<GoPrGeometryBuffer*> GoPrGeometryBuffers;

#endif // GOPRGEOMETRYBUFFER_H
