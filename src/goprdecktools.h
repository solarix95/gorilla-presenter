#ifndef GOPRDECKTOOLS_H
#define GOPRDECKTOOLS_H

#include <QFileSystemWatcher>
#include <QTimer>
#include <QWidget>

class GoPrPlayer;
class GoPrPresentation;
class QTableView;
class QCheckBox;
class QLabel;

class GoPrDeckTools : public QWidget
{
    Q_OBJECT
public:
    GoPrDeckTools(GoPrPlayer &player, QTableView &list);

signals:
    void addCopy(const QString &path);

private:
    void watchDeck();
    void reload();
    void editSlide(const GoPrPresentation &deck);
    void exportDeck(const QString &path, bool pdf);

    GoPrPlayer         &mPlayer;
    QCheckBox          *mLive;
    QLabel             *mStatus;
    QFileSystemWatcher  mWatcher;
    QTimer              mDelay;
};

#endif
