#ifndef GOPRLOGOANIMATION_H
#define GOPRLOGOANIMATION_H

#include <QMatrix4x4>
#include <QList>
#include <QVector3D>
#include "goprlogo.h"
#include "goprgeometrybuffer.h"

class GoPrLogoAnimation
{
public:
    explicit GoPrLogoAnimation(Qtr3dWidget &viewer);
    void clear();

    bool fromJsonFile(const QString &filename);
    bool fromJson(const QByteArray &buffer);
    bool fromVariant(const QVariant &variant);
    void addLogo(const GoPrLogo &logo);
    void render(const QMatrix4x4 &modelView);
    bool animate();

private:
    Qtr3dWidget &mViewer;
    QList<GoPrLogo>            mLogos;
    QList<QVector3D>           mTurnStates;
    QList<GoPrGeometryBuffers> mBuffers;
    QString                    mSourceFileName;
};

#endif // GOPRLOGOANIMATION_H
