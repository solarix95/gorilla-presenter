#include "streams/goprimagestream.h"
#ifdef WITH_OPENCV
#include "streams/gopropencvstream.h"
#else
#include <QDebug>
#endif

//-------------------------------------------------------------------------------------------------
GoPrImageStream::GoPrImageStream()
{
}

//-------------------------------------------------------------------------------------------------
void GoPrImageStream::init()
{
}

//-------------------------------------------------------------------------------------------------
void GoPrImageStream::stop()
{
}

//-------------------------------------------------------------------------------------------------
GoPrImageStream *GoPrImageStream::create(const QString &source)
{
#ifdef WITH_OPENCV
    return new GoPrOpenCvStream(source);
#else
    Q_UNUSED(source)
    qWarning("Stream unavailable: Gorilla Presenter was built without OpenCV.");
    return nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
QString GoPrImageStream::source(const QString &url)
{
    if (!url.startsWith("stream://"))
        return "";
    return url.mid(9);
}

