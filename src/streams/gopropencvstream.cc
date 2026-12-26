#include "streams/gopropencvstream.h"
#include "streams/gopropencvsource.h"
#include <QImage>

//-------------------------------------------------------------------------------------------------
GoPrOpenCvStream::GoPrOpenCvStream(const QString &source)
    : mSource(new GoPrOpenCvSource(source))
{
    connect(mSource, &GoPrOpenCvSource::nextFrame, this, [this](const QImage &image) {
        if (!mStarted) {
            mStarted = true;
            // The player attaches the projector synchronously before this first frame.
            emit ready();
        }
        emit frame(image);
    });
    connect(mSource, &GoPrOpenCvSource::failed, this, &GoPrImageStream::failed);
    mSource->start();
}

//-------------------------------------------------------------------------------------------------
GoPrOpenCvStream::~GoPrOpenCvStream()
{
    stop();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenCvStream::stop()
{
    delete mSource;
    mSource = nullptr;
}
