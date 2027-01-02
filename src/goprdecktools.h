#ifndef GOPRDECKTOOLS_H
#define GOPRDECKTOOLS_H

#include <QFileSystemWatcher>
#include <QTimer>
#include <QWidget>

class GoPrPlayer;
class GoPrPresentation;
class GoPrBreakFrame;
class QTableView;
class QCheckBox;
class QLabel;

class GoPrDeckTools : public QWidget
{
    Q_OBJECT
public:
    GoPrDeckTools(GoPrPlayer &player, QTableView &list);
    void setBreakFrame(GoPrBreakFrame *frame);
    void aiCreate();

signals:
    void addCopy(const QString &path);
    void addPresentation(const QString &path);

private:
    void watchDeck();
    void reload();
    void editSlide(GoPrPresentation &deck);
    void aiEdit(GoPrPresentation &deck);
    void exportDeck(const QString &path, bool pdf);

    GoPrPlayer         &mPlayer;
    QCheckBox          *mLive;
    QLabel             *mStatus;
    QFileSystemWatcher  mWatcher;
    QTimer              mDelay;
    GoPrBreakFrame     *mBreakFrame = nullptr;
};

#endif
