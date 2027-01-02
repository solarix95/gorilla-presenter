#ifndef GOPRCONTROLLER_H
#define GOPRCONTROLLER_H

#include <QWidget>
#include <QImage>
#include "goprpresentation.h"
#include "goprplayer.h"
#include "gopropenglviewer.h"

namespace Ui {
class GoPrEditor;
}

class QPushButton;
class GoPrPresenterView;
class GoPrDeckTools;
class GoPrAbstractSource;
class GoPrAbstractRenderer;
class GoPrController : public QWidget
{
    Q_OBJECT

public:
    explicit GoPrController(QWidget *parent = 0);
    ~GoPrController();

    GoPrPlayer *player();

signals:
    void requestImage(const QString &filename);
    void requestSlide(const QImage &slide);

public slots:
    void init();

protected:
    virtual void closeEvent(QCloseEvent *event) override;

private slots:
    void showProjector();
    void showAbout();
    void openPresentation();
    void newPresentation();

private:
    bool loadPresentation(const QString &path);
    void refreshNavigation();
    void refreshScreens();
    void restoreWindowGeometries();
    void saveWindowGeometries() const;
    QStringList storedPresentationPaths() const;
    void savePresentationListEntry(const QString &path) const;
    void savePresentationSelection() const;

    Ui::GoPrEditor *ui;

    GoPrAbstractRenderer *mRenderer;
    GoPrPlayer            mPlayer;
    GoPrOpenglViewer     *mOpenGlViewer;
    GoPrPresenterView    *mPresenter;
    QPushButton          *mSourceSwitch;
    GoPrDeckTools        *mDeckTools;
    bool                  mPaused = false;
    bool                  mTransitioning = false;
    QTimer                mAdvance;
};

#endif // GOPREDITOR_H
