#ifndef GOPRPRESENTERVIEW_H
#define GOPRPRESENTERVIEW_H

#include <QWidget>
#include <QTimer>

class GoPrAbstractRenderer;
class GoPrPlayer;
class GoPrPresentation;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

class GoPrPresenterView : public QWidget
{
public:
    GoPrPresenterView(GoPrPlayer &player, GoPrAbstractRenderer &renderer, QPushButton *sourceSwitch, QWidget *parent);
    void setNavigationEnabled(bool enabled);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void refresh();
    void updateButtons();
    QImage preview(int index);
    void loadThumbnail();

    GoPrPlayer           &mPlayer;
    GoPrAbstractRenderer &mRenderer;
    GoPrPresentation     *mDeck = nullptr;
    QLabel               *mPosition;
    QLabel               *mCurrent;
    QLabel               *mNext;
    QPlainTextEdit       *mNotes;
    QListWidget          *mSlides;
    QPushButton          *mBack;
    QPushButton          *mForward;
    QTimer                mLoader;
    int                   mThumbnail = 0;
};

#endif
