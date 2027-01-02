#include "gopricons.h"
#include "goprcontroller.h"
#include "goprdecktools.h"
#include "goprbreakframe.h"
#include "goprpresenterview.h"
#include "goprabstractsource.h"
#include "goprstandardrenderer.h"
#include "goprfilesource.h"
#include "goprplayer.h"
#include "goprstackmodel.h"
#include "gopraiprovidersettings.h"
#include "utils/about.h"
#include "ui_gopreditor.h"
#include <QFileDialog>
#include <QDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QSaveFile>
#include <QVBoxLayout>
#include <QFile>
#include <QMessageBox>
#include <QScreen>
#include <QWindow>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSettings>
#include <QFileInfo>

//-------------------------------------------------------------------------------------------------
GoPrController::GoPrController(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::GoPrEditor),
    mRenderer(new GoPrStandardRenderer()),
    mOpenGlViewer(NULL)

{
    ui->setupUi(this);
    setObjectName("controllerWindow");
    auto *helpShortcut = new QShortcut(Qt::Key_F1, this);
    helpShortcut->setObjectName("keyboardHelpShortcut");
    connect(helpShortcut, &QShortcut::activated, this, [this]() {
        QMessageBox::information(this, tr("Keyboard shortcuts"),
            tr("Controller and projector shortcuts:\n\n"
               "Left / Right or PageUp / PageDown — previous / next slide\n"
               "Up / Down — previous / next presentation\n"
               ". — pause or resume the projector\n"
               "F5 / F6 / F7 — cube / rotate / slide transition\n"
               "F11 — toggle projector full screen\n"
               "Esc — leave projector full screen\n"
               "L — toggle the laser pointer\n"
               "A — draw freehand annotations, E — erase annotations\n"
               "C — switch camera / presentation in presenter view\n"
               "F1 — show this help"));
    });
    ui->playbackStatus->hide();
    connect(&mPlayer, &GoPrPlayer::playbackMessage, this, [this](const QString &text) {
        ui->playbackStatus->setText(text);
        ui->playbackStatus->setVisible(!text.isEmpty());
    });
#ifndef WITH_OPENCV
    ui->btnShowCamera->setEnabled(false);
    ui->spinBox->setEnabled(false);
    ui->cameraHelp->setText(tr("Camera input requires a build with OpenCV."));
    ui->btnShowCamera->setToolTip(ui->cameraHelp->text());
#else
    auto *cameraStatus = new QLabel;
    cameraStatus->setObjectName("cameraStatus");
    cameraStatus->setWordWrap(true);
    cameraStatus->setTextFormat(Qt::PlainText);
    ui->gridLayout_2->addWidget(cameraStatus, 4, 0, 1, 2);
    cameraStatus->hide();
#ifdef Q_OS_LINUX
    // Query the kernel label without opening the camera or interrupting capture.
    const auto updateDeviceName = [this](int index) {
        QFile name(QStringLiteral("/sys/class/video4linux/video%1/name").arg(index));
        const QString label = name.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(name.readLine()).trimmed() : QString();
        ui->spinBox->setSuffix(label.isEmpty() ? QString() : QStringLiteral(" · ") + label);
    };
    connect(ui->spinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, updateDeviceName);
    updateDeviceName(ui->spinBox->value());
#endif
    ui->spinBox->setKeyboardTracking(false);
    ui->spinBox->setToolTip(tr("Camera device number, starting at 0"));
    auto selectCamera = [this, cameraStatus]() {
        if (ui->btnShowCamera->isChecked()) {
            cameraStatus->setText(tr("Opening camera %1…").arg(ui->spinBox->value()));
            cameraStatus->show();
            mPlayer.showCamera(ui->spinBox->value());
        }
    };
    connect(ui->spinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, selectCamera);
    connect(ui->btnShowCamera, &QRadioButton::toggled, this,
            [this, cameraStatus, selectCamera](bool active) {
        if (active) {
            selectCamera();
        } else {
            cameraStatus->hide();
            mPlayer.showPresentation();
        }
    });
    connect(&mPlayer, &GoPrPlayer::cameraReady, cameraStatus, &QLabel::hide);
    connect(&mPlayer, &GoPrPlayer::cameraFailed, this, [this, cameraStatus](const QString &error) {
        ui->btnShowPresentation->setChecked(true);
        cameraStatus->setText(error);
        cameraStatus->show();
    });
#endif
    setWindowIcon(QIcon(":resources/icons8-gorilla-50.png"));

    connect(ui->btnNew, &QPushButton::clicked, this, &GoPrController::newPresentation);
    ui->btnShowProjector->setToolTip(tr("Show the audience window"));
    connect(ui->btnOpen, &QPushButton::clicked, this, &GoPrController::openPresentation);
    GoPrIcons::apply(ui->btnPrevious, GoPrIcons::Previous, tr("Previous"));
    GoPrIcons::apply(ui->btnNext, GoPrIcons::Next, tr("Next"));
    connect(ui->btnPrevious, &QPushButton::clicked, &mPlayer, &GoPrPlayer::prevSlide);
    connect(ui->btnNext, &QPushButton::clicked, &mPlayer, &GoPrPlayer::nextSlide);
    connect(&mPlayer, &GoPrPlayer::currentPresentationChanged, this, [this]() {
        savePresentationSelection();
        refreshNavigation();
    });
    connect(&mPlayer, QOverload<>::of(&GoPrPlayer::currentSlideChanged), this, &GoPrController::refreshNavigation);
    connect(ui->btnShowCamera, &QRadioButton::toggled, this, &GoPrController::refreshNavigation);
    connect(ui->btnShowProjector, SIGNAL(clicked(bool)), this, SLOT(showProjector()));
    connect(ui->btnAbout, SIGNAL(clicked(bool)), this, SLOT(showAbout()));

    mRenderer->setParent(this);
    ui->stackView->setModel(new GoPrStackModel(this, &mPlayer));
    auto *header = ui->stackView->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    ui->stackView->verticalHeader()->hide();
    mDeckTools = new GoPrDeckTools(mPlayer, *ui->stackView);
    ui->gridLayout_3->addWidget(mDeckTools, 1, 0, 1, 2);
    connect(mDeckTools, &GoPrDeckTools::addCopy, this, [this](const QString &path) {
        if (loadPresentation(path))
            ui->stackView->scrollToBottom();
    });
    connect(mDeckTools, &GoPrDeckTools::addPresentation, this, [this](const QString &path) {
        if (loadPresentation(path)) {
            ui->stackView->scrollToBottom();
            mPlayer.setCurrent(mPlayer.count() - 1);
        }
    });
    mSourceSwitch = new QPushButton;
    mSourceSwitch->setObjectName("presenterSourceSwitch");
    mPresenter = new GoPrPresenterView(mPlayer, *mRenderer, mSourceSwitch, this);
    mPresenter->setObjectName("presenterWindow");
    // Use the controller's source selection so both windows share one capture session.
    connect(mSourceSwitch, &QPushButton::clicked, this, [this]() {
        auto *target = ui->btnShowCamera->isChecked() ? ui->btnShowPresentation : ui->btnShowCamera;
        target->click();
    });
    connect(new QShortcut(Qt::Key_C, mPresenter), &QShortcut::activated, mSourceSwitch, &QPushButton::click);
    auto *openPresenter = new QPushButton(tr("Presenter view"));
    openPresenter->setToolTip(tr("Show private slide previews, notes and timer on your screen"));
    ui->horizontalLayout->insertWidget(3, openPresenter);
    auto *presenter = mPresenter;
    connect(openPresenter, &QPushButton::clicked, mPresenter, [presenter]() {
        presenter->show();
        presenter->raise();
        presenter->activateWindow();
    });
    refreshNavigation();
    mPlayer.setRenderer(mRenderer);

    mOpenGlViewer = new GoPrOpenglViewer();
    mOpenGlViewer->setObjectName("projectorWindow");
    auto *settings = new QDialog(this);
    settings->setWindowTitle(tr("Settings"));
    settings->setObjectName("settingsDialog");
    auto *pages = new QVBoxLayout(settings);
    auto *languageRow = new QHBoxLayout;
    languageRow->addWidget(new QLabel(tr("Language:"), settings));
    auto *language = new QComboBox(settings);
    language->setObjectName(QStringLiteral("languageSelector"));
    language->addItem(tr("System language"), QStringLiteral("system"));
    language->addItem(tr("English"), QStringLiteral("en"));
    language->addItem(tr("German"), QStringLiteral("de"));
    QSettings languageSettings;
    const int languageIndex = language->findData(languageSettings.value(
        QStringLiteral("ui/language"), QStringLiteral("system")));
    language->setCurrentIndex(languageIndex >= 0 ? languageIndex : 0);
    languageRow->addWidget(language, 1);
    pages->addLayout(languageRow);
    pages->addWidget(ui->settingsTabs);
    auto *breakFrame = new GoPrBreakFrame(*mOpenGlViewer, mPlayer, ui->settingsTabs);
    mDeckTools->setBreakFrame(breakFrame);
    ui->settingsTabs->addTab(breakFrame, tr("Break screen"));
    ui->settingsTabs->addTab(new GoPrAiProviderSettingsPage(ui->settingsTabs), tr("AI providers"));
    connect(language, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this, language](int index) {
        QSettings settings;
        settings.setValue(QStringLiteral("ui/language"), language->itemData(index));
        QMessageBox::information(this, tr("Language"),
            tr("The language change will take effect after restarting Gorilla Presenter."));
    });
    connect(ui->btnSettings, &QPushButton::clicked, settings, [settings]() {
        settings->show();
        settings->raise();
        settings->activateWindow();
    });
    connect(ui->btnFullScreen, &QPushButton::clicked, this, [this]() {
        mOpenGlViewer->setWindowState(mOpenGlViewer->windowState() ^ Qt::WindowFullScreen);
        showProjector();
    });
    connect(ui->breakToggle, &QPushButton::clicked, mOpenGlViewer, &GoPrOpenglViewer::setPaused);
    GoPrIcons::apply(ui->breakToggle, GoPrIcons::Pause, tr("Pause (.)"));
    connect(mOpenGlViewer, &GoPrOpenglViewer::pausedChanged, this, [this](bool paused) {
        mPaused = paused;
        ui->breakToggle->setChecked(paused);
        GoPrIcons::apply(ui->breakToggle, paused ? GoPrIcons::Resume : GoPrIcons::Pause,
                         paused ? tr("Resume (.)") : tr("Pause (.)"));
        refreshNavigation();
    });

    auto *duration = new QSpinBox;
    duration->setObjectName("transitionDuration");
    // Allow slow demonstrations up to ten seconds, with zero for cuts.
    duration->setRange(0, 10000);
    duration->setSuffix(tr(" ms"));
    duration->setValue(GoPrTransition::DefaultDurationMs);
    duration->setToolTip(tr("Transition duration in milliseconds (0 for a cut)"));
    ui->presentationForm->setWidget(1, QFormLayout::FieldRole, duration);
    connect(duration, QOverload<int>::of(&QSpinBox::valueChanged),
            mOpenGlViewer, &GoPrOpenglViewer::setTransitionDuration);

    mAdvance.setSingleShot(true);
    mAdvance.setTimerType(Qt::PreciseTimer);
    connect(&mAdvance, &QTimer::timeout, &mPlayer, &GoPrPlayer::nextSlide);
    connect(mOpenGlViewer, &GoPrOpenglViewer::transitioningChanged, this, [this](bool active) {
        mTransitioning = active;
        refreshNavigation();
    });

    // Shortcut order differs from the viewer enum, so store the type with each item.
    auto *combo = ui->transitionCombo;
    const auto addTransition = [this, combo](const QString &name, Qt::Key key,
                                             GoPrOpenglViewer::Transition type) {
        const QKeySequence shortcut(key);
        combo->addItem(tr("%1 (%2)").arg(name, shortcut.toString()), int(type));
        // The combo now lives in a separate window with its own shortcut scope.
        const auto select = [this, type]() { mOpenGlViewer->setTransition(type); };
        connect(new QShortcut(shortcut, this), &QShortcut::activated, this, select);
        connect(new QShortcut(shortcut, combo), &QShortcut::activated, this, select);
    };
    addTransition(tr("Cube"), Qt::Key_F5, GoPrOpenglViewer::Cube);
    addTransition(tr("Rotate"), Qt::Key_F6, GoPrOpenglViewer::Rotate);
    addTransition(tr("Slide"), Qt::Key_F7, GoPrOpenglViewer::Slide);

    connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this, combo](int index) {
        if (index >= 0)
            mOpenGlViewer->setTransition(combo->itemData(index).toInt());
    });
    connect(mOpenGlViewer, &GoPrOpenglViewer::transitionChanged, combo, [combo](int type) {
        // Reflect projector shortcuts without queuing a second preview.
        const QSignalBlocker blocker(combo);
        combo->setCurrentIndex(combo->findData(type));
    });

    QObject::connect(this, SIGNAL(requestImage(QString)), mOpenGlViewer, SLOT(showLiveImage(QString)));
    QObject::connect(mOpenGlViewer, SIGNAL(viewerReady()), this, SLOT(init()));

    QObject::connect(player(), SIGNAL(slideTo(QImage)), mOpenGlViewer, SLOT(toSlide(QImage)));
    QObject::connect(player(), SIGNAL(slideFrom(QImage)), mOpenGlViewer, SLOT(fromSlide(QImage)));
    QObject::connect(player(), SIGNAL(slideTo(GoPrImageStream*)), mOpenGlViewer, SLOT(toStream(GoPrImageStream*)));
    QObject::connect(player(), SIGNAL(slideFrom(GoPrImageStream*)), mOpenGlViewer, SLOT(fromStream(GoPrImageStream*)));
    QObject::connect(player(), SIGNAL(requestBackground(QColor)), mOpenGlViewer, SLOT(toColor(QColor)));
    QObject::connect(mOpenGlViewer, SIGNAL(requestNextSlide()), player(), SLOT(nextSlide()));
    QObject::connect(mOpenGlViewer, SIGNAL(requestPreviousSlide()), player(), SLOT(prevSlide()));
    QObject::connect(mOpenGlViewer, SIGNAL(requestNextPresentation()), player(), SLOT(nextPresentation()));
    QObject::connect(mOpenGlViewer, SIGNAL(requestPreviousPresentation()), player(), SLOT(prevPresentation()));

    mOpenGlViewer->show();

    connect(qApp, &QGuiApplication::screenAdded, this, &GoPrController::refreshScreens);
    connect(qApp, &QGuiApplication::screenRemoved, this, &GoPrController::refreshScreens);
    connect(mOpenGlViewer->windowHandle(), &QWindow::screenChanged, this, &GoPrController::refreshScreens);
    connect(ui->outputScreen, QOverload<int>::of(&QComboBox::activated),
            this, [this](int index) {
        auto *screen = QGuiApplication::screens().value(index);
        if (!screen || screen == mOpenGlViewer->screen())
            return;
        // Switching screens does not move a top-level window within a virtual desktop.
        const auto state = mOpenGlViewer->windowState();
        mOpenGlViewer->showNormal();
        mOpenGlViewer->windowHandle()->setScreen(screen);
        mOpenGlViewer->move(screen->availableGeometry().center() - mOpenGlViewer->rect().center());
        mOpenGlViewer->setWindowState(state);
        showProjector();
    });
    refreshScreens();
    restoreWindowGeometries();
}

//-------------------------------------------------------------------------------------------------
GoPrController::~GoPrController()
{
    delete mOpenGlViewer;
    delete ui;
}

//-------------------------------------------------------------------------------------------------
GoPrPlayer *GoPrController::player()
{
    return &mPlayer;
}

//-------------------------------------------------------------------------------------------------
void GoPrController::init()
{
    if (mPlayer.count())
        return;

    QStringList paths;
    for (const QString &arg : qApp->arguments().mid(1)) {
        if (!arg.startsWith("--logo=") && arg.endsWith(".json", Qt::CaseInsensitive))
            paths.append(arg);
    }
    const bool commandLineDecks = !paths.isEmpty();
    if (paths.isEmpty())
        paths = storedPresentationPaths();
    if (paths.isEmpty())
        paths.append(":/demos/hello.json");
    for (const QString &path : paths)
        loadPresentation(path);
    if (!commandLineDecks) {
        QSettings settings;
        const QString savedPath = settings.value(QStringLiteral("presentations/currentPath")).toString();
        int saved = settings.value(QStringLiteral("presentations/current"), 0).toInt();
        if (!savedPath.isEmpty()) {
            for (int i = 0; i < mPlayer.count(); ++i) {
                if (QFileInfo(mPlayer.presentation(i)->url()).absoluteFilePath() == savedPath) {
                    saved = i;
                    break;
                }
            }
        }
        if (saved >= 0 && saved < mPlayer.count())
            mPlayer.setCurrent(saved);
    }
    refreshNavigation();
}

//-------------------------------------------------------------------------------------------------
bool GoPrController::loadPresentation(const QString &path)
{
    auto *source = new GoPrFileSource(path);
    auto *deck = new GoPrPresentation(source);
    deck->setParent(&mPlayer);
    deck->init();
    if (!deck->slideCount()) {
        const QString detail = source->errorString().isEmpty() ? deck->lastError() : source->errorString();
        auto *message = new QMessageBox(QMessageBox::Warning, tr("Cannot open presentation"),
                                        path + "\n" + detail, QMessageBox::Ok, this);
        message->setAttribute(Qt::WA_DeleteOnClose);
        message->setTextFormat(Qt::PlainText);
        message->open();
        delete deck;
        return false;
    }
    connect(deck, &GoPrPresentation::resourceUnavailable, this, [this, deck](const QString &name) {
        ui->playbackStatus->setText(tr("%1, slide %2: missing or empty resource %3")
            .arg(deck->title()).arg(deck->currentSlide() + 1).arg(name));
        ui->playbackStatus->show();
    });
    mPlayer.addPresentation(deck);
    savePresentationListEntry(path);
    return true;
}

//-------------------------------------------------------------------------------------------------
void GoPrController::refreshNavigation()
{
    const auto *deck = mPlayer.presentation();
    const bool presenting = !mPaused && !ui->btnShowCamera->isChecked();
    ui->stackView->setEnabled(presenting);
    mDeckTools->setEnabled(presenting && deck);
    mPresenter->setNavigationEnabled(presenting);
    ui->btnOpen->setEnabled(presenting);
    ui->btnNew->setEnabled(presenting);
    ui->positionLabel->setText(deck && deck->currentSlide() >= 0
        ? tr("%1 / %2").arg(deck->currentSlide() + 1).arg(deck->slideCount()) : tr("No slide"));
    ui->btnPrevious->setEnabled(presenting && deck && deck->currentSlide() > 0);
    const bool canAdvance = presenting && deck && deck->currentSlide() >= 0
                            && deck->currentSlide() + 1 < deck->slideCount();
    ui->btnNext->setEnabled(canAdvance);
    // Give every settled slide its full reading time, including after a break.
    mAdvance.stop();
    if (canAdvance && !mTransitioning) {
        const int delay = deck->slideString(deck->currentSlide(), "advance-ms").toString().toInt();
        if (delay > 0)
            mAdvance.start(delay);
    }
#ifdef WITH_OPENCV
    ui->btnShowCamera->setEnabled(deck != nullptr);
    ui->btnShowCamera->setToolTip(deck ? tr("Switch to the device selected in Settings")
                                       : tr("Open a presentation to enable the camera."));
#endif
    mSourceSwitch->setToolTip(ui->btnShowCamera->toolTip());
    mSourceSwitch->setEnabled(ui->btnShowCamera->isEnabled());
    mSourceSwitch->setText(ui->btnShowCamera->isChecked() ? tr("Show presentation (C)") : tr("Show camera (C)"));
}

//-------------------------------------------------------------------------------------------------
void GoPrController::refreshScreens()
{
    auto *combo = ui->outputScreen;
    const auto screens = QGuiApplication::screens();
    combo->clear();
    // Identical monitor models can report the same name.
    for (int i = 0; i < screens.size(); ++i)
        combo->addItem(tr("%1 — %2").arg(i + 1).arg(screens.at(i)->name()));
    combo->setCurrentIndex(screens.indexOf(mOpenGlViewer->screen()));
    combo->setEnabled(screens.size() > 1);
    combo->setToolTip(screens.size() > 1 ? tr("Choose the audience display")
                                        : tr("Connect a second display to choose an output screen."));
}

//-------------------------------------------------------------------------------------------------
void GoPrController::closeEvent(QCloseEvent *event)
{
    saveWindowGeometries();
    savePresentationSelection();
    qApp->quit();
    QWidget::closeEvent(event);
}

QStringList GoPrController::storedPresentationPaths() const
{
    QSettings settings;
    const QStringList stored = settings.value(QStringLiteral("presentations/list")).toStringList();
    QStringList valid;
    for (const QString &path : stored) {
        const QFileInfo info(path);
        if (!info.exists() || !info.isFile() || !info.isReadable())
            continue;
        const QString absolutePath = info.absoluteFilePath();
        if (!valid.contains(absolutePath))
            valid.append(absolutePath);
    }
    if (valid != stored) {
        settings.setValue(QStringLiteral("presentations/list"), valid);
        settings.sync();
    }
    return valid;
}

void GoPrController::savePresentationListEntry(const QString &path) const
{
    if (path.isEmpty() || path.startsWith(QLatin1String(":")))
        return;
    const QString storedPath = QFileInfo(path).absoluteFilePath();
    QSettings settings;
    QStringList paths = settings.value(QStringLiteral("presentations/list")).toStringList();
    if (!paths.contains(storedPath)) {
        paths.append(storedPath);
        settings.setValue(QStringLiteral("presentations/list"), paths);
        settings.sync();
    }
}

void GoPrController::savePresentationSelection() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("presentations/current"), mPlayer.current());
    const auto *deck = mPlayer.presentation();
    if (deck && !deck->url().startsWith(QLatin1String(":")))
        settings.setValue(QStringLiteral("presentations/currentPath"), QFileInfo(deck->url()).absoluteFilePath());
    settings.sync();
}

namespace {
QString screenSignature()
{
    QStringList sizes;
    const auto screens = QGuiApplication::screens();
    for (const QScreen *screen : screens)
        sizes.append(QStringLiteral("%1x%2").arg(screen->size().width()).arg(screen->size().height()));
    sizes.sort();
    return QString::number(screens.size()) + QLatin1Char(':') + sizes.join(QLatin1Char(','));
}
}

void GoPrController::restoreWindowGeometries()
{
    QSettings settings;
    if (settings.value("windows/screenSignature").toString() != screenSignature())
        return;
    const auto restore = [&settings](QWidget *window, const QString &key) {
        const QByteArray geometry = settings.value("windows/" + key).toByteArray();
        if (!geometry.isEmpty())
            window->restoreGeometry(geometry);
    };
    restore(this, "controllerGeometry");
    restore(mPresenter, "presenterGeometry");
    restore(mOpenGlViewer, "projectorGeometry");
}

void GoPrController::saveWindowGeometries() const
{
    QSettings settings;
    settings.setValue("windows/screenSignature", screenSignature());
    settings.setValue("windows/controllerGeometry", saveGeometry());
    settings.setValue("windows/presenterGeometry", mPresenter->saveGeometry());
    settings.setValue("windows/projectorGeometry", mOpenGlViewer->saveGeometry());
}

//-------------------------------------------------------------------------------------------------
void GoPrController::showProjector()
{
    Q_ASSERT(mOpenGlViewer);
    if (mOpenGlViewer->windowState() == Qt::WindowMinimized)
        mOpenGlViewer->showNormal();
    if (!mOpenGlViewer->isVisible())
        mOpenGlViewer->show();
    mOpenGlViewer->raise();
}

//-------------------------------------------------------------------------------------------------
void GoPrController::showAbout()
{
    QMessageBox::about(this, "Gorilla Presenter", tr("Gorilla Presenter\nVersion " VERSION "\nCopyright (C) by Roman Held\n\n" LICENSE));
}

//-------------------------------------------------------------------------------------------------
void GoPrController::openPresentation()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Open presentation"), {},
                                                       tr("Presentations (*.json *.JSON)"));
    if (ui->btnOpen->isEnabled() && !path.isEmpty() && loadPresentation(path))
        mPlayer.setCurrent(mPlayer.count() - 1);
}

//-------------------------------------------------------------------------------------------------
void GoPrController::newPresentation()
{
    const QStringList templates{tr("Starter — plain slides"), tr("Corporate — master layout"),
                                tr("AI — create from a description")};
    bool accepted = false;
    const QString selected = QInputDialog::getItem(this, tr("New presentation"),
                                                    tr("Choose a template"), templates, 0, false,
                                                    &accepted);
    if (!accepted)
        return;
    if (selected.startsWith(tr("AI"))) {
        mDeckTools->aiCreate();
        return;
    }
    QFileDialog dialog(this, tr("New presentation"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilter(tr("Presentations (*.json)"));
    dialog.setDefaultSuffix("json");
    if (!dialog.exec())
        return;

    const QString path = dialog.selectedFiles().first();
    const QString templatePath = selected.startsWith(tr("Corporate"))
        ? QStringLiteral(":/demos/corporate.json") : QStringLiteral(":/demos/starter.json");
    QFile starter(templatePath);
    QSaveFile output(path);
    if (!starter.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("New presentation"), starter.errorString());
        return;
    }
    const auto data = starter.readAll();
    if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit()) {
        QMessageBox::warning(this, tr("New presentation"), output.errorString());
        return;
    }
    if (loadPresentation(path)) {
        ui->stackView->scrollToBottom();
        mPlayer.setCurrent(mPlayer.count() - 1);
    }
}
