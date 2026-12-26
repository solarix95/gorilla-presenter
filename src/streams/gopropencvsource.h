#ifndef GOPROPENCVSOURCE_H
#define GOPROPENCVSOURCE_H

#include <QThread>

class GoPrOpenCvSource : public QThread
{
    Q_OBJECT
public:
    explicit GoPrOpenCvSource(const QString &source);
    ~GoPrOpenCvSource() override;

signals:
    void nextFrame(const QImage &image);
    void failed(const QString &message);

protected:
    void run() override;

private:
    const QString mSource;
};

#endif // GOPROPENCVSOURCE_H
