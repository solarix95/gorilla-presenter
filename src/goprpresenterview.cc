#include "gopricons.h"
#include "goprpresenterview.h"
#include "goprabstractrenderer.h"
#include "goprplayer.h"
#include "streams/goprimagestream.h"
#include <QElapsedTimer>
#include <QGridLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QScrollBar>

namespace {
class Preview : public QLabel
{
public:
    Preview()
    {
        setAlignment(Qt::AlignCenter);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        const auto image = pixmap();
        if (image.isNull())
            return QLabel::paintEvent(event);

        QRect target(QPoint(), image.size().scaled(size(), Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawPixmap(target, image);
    }
};

class TalkTimer : public QWidget
{
public:
    TalkTimer()
    {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *toggle = new QPushButton;
        GoPrIcons::apply(toggle, GoPrIcons::Alarm, tr("Start timer"));
        auto *reset = new QPushButton;
        GoPrIcons::apply(reset, GoPrIcons::Reset, tr("Reset"));
        layout->addWidget(mTime);
        layout->addWidget(toggle);
        layout->addWidget(reset);

        // Repaint four times per second, but measure elapsed time independently
        // of delayed GUI events during transitions.
        mTick.setInterval(250);
        connect(&mTick, &QTimer::timeout, this, &TalkTimer::updateTime);
        connect(toggle, &QPushButton::clicked, this, [this, toggle]() {
            if (mTick.isActive()) {
                mElapsed += mRun.elapsed();
                mTick.stop();
                GoPrIcons::apply(toggle, GoPrIcons::Resume, tr("Resume timer"));
            } else {
                mRun.start();
                mTick.start();
                GoPrIcons::apply(toggle, GoPrIcons::Pause, tr("Pause timer"));
            }
            updateTime();
        });
        connect(reset, &QPushButton::clicked, this, [this, toggle]() {
            mTick.stop();
            mElapsed = 0;
            GoPrIcons::apply(toggle, GoPrIcons::Alarm, tr("Start timer"));
            updateTime();
        });
    }

private:
    void updateTime()
    {
        const auto seconds = (mElapsed + (mTick.isActive() ? mRun.elapsed() : 0)) / 1000;
        mTime->setText(QStringLiteral("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0'))
                       .arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0')));
    }

    QLabel *mTime = new QLabel("00:00:00");
    QTimer mTick;
    QElapsedTimer mRun;
    qint64 mElapsed = 0;
};
}

//-------------------------------------------------------------------------------------------------
GoPrPresenterView::GoPrPresenterView(GoPrPlayer &player, GoPrAbstractRenderer &renderer, QPushButton *sourceSwitch, QWidget *parent)
    : QWidget(parent, Qt::Window)
    , mPlayer(player)
    , mRenderer(renderer)
    , mPosition(new QLabel)
    , mCurrent(new Preview)
    , mNext(new Preview)
    , mNotes(new QPlainTextEdit)
    , mSlides(new QListWidget)
    , mBack(new QPushButton)
    , mForward(new QPushButton)
{
    setWindowTitle(tr("Presenter view"));
    resize(960, 640);
    auto *layout = new QGridLayout(this);
    auto *bar = new QHBoxLayout;
    GoPrIcons::apply(mBack, GoPrIcons::Previous, tr("Previous"));
    GoPrIcons::apply(mForward, GoPrIcons::Next, tr("Next"));
    bar->addWidget(mBack);
    bar->addWidget(mForward);
    bar->addWidget(mPosition);
    bar->addWidget(sourceSwitch);
    bar->addStretch();
    bar->addWidget(new TalkTimer);
    layout->addLayout(bar, 0, 0, 1, 2);
    layout->addWidget(new QLabel(tr("Current slide")), 1, 0);
    layout->addWidget(new QLabel(tr("Next slide")), 1, 1);
    layout->addWidget(mCurrent, 2, 0);
    layout->addWidget(mNext, 2, 1);
    layout->setRowStretch(2, 3);
    layout->setColumnStretch(0, 1);
    layout->setColumnStretch(1, 1);
    layout->addWidget(new QLabel(tr("Speaker notes")), 3, 0, 1, 2);
    mNotes->setReadOnly(true);
    layout->addWidget(mNotes, 4, 0, 1, 2);
    layout->setRowStretch(4, 1);

    // Reserve a single horizontal strip, including slide numbers and scrollbar.
    const QSize thumbnail(128, 72);
    mSlides->setViewMode(QListView::IconMode);
    mSlides->setMovement(QListView::Static);
    mSlides->setWrapping(false);
    mSlides->setIconSize(thumbnail);
    mSlides->setGridSize(thumbnail + QSize(12, fontMetrics().height() + 12));
    mSlides->setFixedHeight(mSlides->gridSize().height() + mSlides->horizontalScrollBar()->sizeHint().height()
                            + 2 * mSlides->frameWidth());
    mSlides->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(mSlides, 5, 0, 1, 2);

    connect(mBack, &QPushButton::clicked, &player, &GoPrPlayer::prevSlide);
    connect(mForward, &QPushButton::clicked, &player, &GoPrPlayer::nextSlide);
    connect(mSlides, &QListWidget::currentRowChanged, this, [this](int index) {
        if (mSlides->isEnabled() && mDeck && index >= 0)
            mDeck->setCurrentSlide(index);
    });
    connect(&player, &GoPrPlayer::currentPresentationChanged, this, &GoPrPresenterView::refresh);
    connect(&player, QOverload<>::of(&GoPrPlayer::currentSlideChanged), this, &GoPrPresenterView::refresh);
    // Yield between slides so opening a large deck does not render it all at once.
    mLoader.setInterval(30);
    connect(&mLoader, &QTimer::timeout, this, &GoPrPresenterView::loadThumbnail);
}

//-------------------------------------------------------------------------------------------------
void GoPrPresenterView::setNavigationEnabled(bool enabled)
{
    mSlides->setEnabled(enabled);
    updateButtons();
}

void GoPrPresenterView::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    refresh();
}

//-------------------------------------------------------------------------------------------------
QImage GoPrPresenterView::preview(int index)
{
    // A missing resource on a future slide must not report a playback error on the current one.
    const QSignalBlocker blocker(mDeck);
    return mRenderer.render(*mDeck, index);
}

//-------------------------------------------------------------------------------------------------
void GoPrPresenterView::updateButtons()
{
    const int index = mDeck ? mDeck->currentSlide() : -1;
    const int count = mSlides->count();
    const bool active = mSlides->isEnabled() && index >= 0;
    mBack->setEnabled(active && index > 0);
    mForward->setEnabled(active && index + 1 < count);
}

void GoPrPresenterView::refresh()
{
    if (!isVisible())
        return;

    const QSignalBlocker blocker(mSlides);
    if (mDeck != mPlayer.presentation()) {
        if (mDeck)
            disconnect(mDeck, &GoPrPresentation::changed, this, nullptr);
        mDeck = mPlayer.presentation();
        if (mDeck) {
            connect(mDeck, &GoPrPresentation::changed, this, [this]() {
                mLoader.stop();
                disconnect(mDeck, &GoPrPresentation::changed, this, nullptr);
                mDeck = nullptr;
                refresh();
            });
        }
        mSlides->clear();
        mThumbnail = 0;
        for (int i = 0; mDeck && i < mDeck->slideCount(); ++i)
            mSlides->addItem(QString::number(i + 1));
    }

    const int index = mDeck ? mDeck->currentSlide() : -1;
    const int count = mSlides->count();
    updateButtons();
    mPosition->setText(tr("Slide %1 of %2").arg(index + 1).arg(count));
    mSlides->setCurrentRow(index);
    if (index < 0) {
        mCurrent->setText(tr("Open a presentation"));
        mNext->clear();
        mNotes->clear();
        return;
    }

    mNotes->setPlainText(mDeck->slideString(index, "notes").toString());
    const auto display = [this](QLabel *label, int row) {
        // Never open an additional capture device or video decoder for previews.
        if (!GoPrImageStream::source(mDeck->slideString(row, "background").toString()).isEmpty())
            label->setText(tr("Live stream / video"));
        else
            label->setPixmap(QPixmap::fromImage(preview(row)));
    };
    display(mCurrent, index);
    if (index + 1 < count)
        display(mNext, index + 1);
    else
        mNext->setText(tr("End of presentation"));
    if (mThumbnail < count)
        mLoader.start();
}

//-------------------------------------------------------------------------------------------------
void GoPrPresenterView::loadThumbnail()
{
    if (!isVisible() || mThumbnail >= mSlides->count()) {
        mLoader.stop();
        return;
    }

    const int row = mThumbnail++;
    auto *item = mSlides->item(row);
    if (!GoPrImageStream::source(mDeck->slideString(row, "background").toString()).isEmpty())
        item->setText(tr("%1 · Stream").arg(row + 1));
    else {
        auto image = preview(row).scaled(mSlides->iconSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        // Keep white slides visible against the list background.
        QPainter painter(&image);
        painter.setPen(palette().mid().color());
        painter.drawRect(image.rect().adjusted(0, 0, -1, -1));
        painter.end();
        item->setIcon(QPixmap::fromImage(image));
    }
}
