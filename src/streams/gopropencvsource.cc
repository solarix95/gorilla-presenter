#include "streams/gopropencvsource.h"
#include <QElapsedTimer>
#include <QImage>
#include <opencv2/videoio.hpp>

GoPrOpenCvSource::GoPrOpenCvSource(const QString &source)
    : mSource(source)
{
}

//-------------------------------------------------------------------------------------------------
GoPrOpenCvSource::~GoPrOpenCvSource()
{
    // The capture handle belongs to run(). Join before destroying the thread.
    requestInterruption();
    wait();
}

//-------------------------------------------------------------------------------------------------
void GoPrOpenCvSource::run()
{
    const bool camera = mSource.startsWith(':');
    const int index = mSource.mid(1).toInt();
    const QString name = camera ? tr("Camera %1").arg(index) : mSource;
    try {
        cv::VideoCapture capture;
        const bool opened = camera ? capture.open(index) : capture.open(mSource.toStdString());
        if (!opened) {
            emit failed(tr("%1 could not be opened. Check the device, permissions or file.").arg(name));
            return;
        }

        // Keep the original 30 fps limit without adding a full delay after blocking reads.
        constexpr int frameIntervalMs = 1000 / 30;
        bool hasFrame = false;
        while (!isInterruptionRequested()) {
            QElapsedTimer elapsed;
            elapsed.start();
            cv::Mat frame;
            if (!capture.read(frame) || frame.empty()) {
                // Local videos loop. A disconnected camera must not reopen silently.
                if (!camera && hasFrame && capture.open(mSource.toStdString())) {
                    hasFrame = false;
                    continue;
                }
                emit failed(tr("%1 stopped delivering frames.").arg(name));
                return;
            }
            if (frame.type() != CV_8UC3) {
                emit failed(tr("%1 returned an unsupported image format.").arg(name));
                return;
            }
            // OpenCV reuses frame storage before the GUI receives the queued signal.
            const QImage image(frame.data, frame.cols, frame.rows, frame.step, QImage::Format_BGR888);
            emit nextFrame(image.copy());
            hasFrame = true;
            const auto remaining = frameIntervalMs - elapsed.elapsed();
            if (remaining > 0)
                msleep(remaining);
        }
    } catch (const cv::Exception &error) {
        emit failed(tr("%1: %2").arg(name, QString::fromUtf8(error.what())));
    }
}
