#ifndef GOPROPENCVSTREAM_H
#define GOPROPENCVSTREAM_H

#include "goprimagestream.h"
#include <QThread>
#include <QString>

class GoPrOpenCvSource;
class GoPrOpenCvStream : public GoPrImageStream
{
    Q_OBJECT
public:
    GoPrOpenCvStream(const QString &source);
    ~GoPrOpenCvStream();

    void stop() override;

private:
    GoPrOpenCvSource *mSource;
    bool mStarted = false;
};

#endif // GOPROPENCVSTREAM_H
