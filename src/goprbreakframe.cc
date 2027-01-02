#include "gopricons.h"
#include "goprbreakframe.h"
#include "goprbreakprofile.h"
#include "goprplayer.h"
#include "goprfilesource.h"
#include "gopropenglviewer.h"
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSaveFile>
#include <QScreen>
#include <QSignalBlocker>

namespace {
constexpr auto settingsKey = "Break/defaultAnimation";
constexpr double ticksPerSecond = 1000.0 / GoPrOpenglViewer::AnimationTickMs;

QByteArray configuration(const QJsonArray &logos, const QColor &color)
{
    QJsonObject object{{"logos", logos}};
    // An omitted background follows the slide, including for older JSON files.
    if (color.isValid())
        object.insert("background", color.name());
    return QJsonDocument(object).toJson();
}

// Absolute paths keep desktop shortcuts independent of the launch directory.
QString mediaPath(const QString &value, const QString &file = {})
{
    if (value.isEmpty())
        return {};
    const QString prefix = "stream://";
    const bool stream = value.startsWith(prefix);
    const QString name = stream ? value.mid(prefix.size()) : value;
    if (stream && name.startsWith(':'))
        return value;
    const QString path = GoPrFileSource::findFile(name, file);
    if (stream && path.isEmpty())
        return value;
    const QString absolute = path.isEmpty() ? QFileInfo(file).dir().absoluteFilePath(name)
                                            : QFileInfo(path).absoluteFilePath();
    return stream ? prefix + absolute : absolute;
}
}

//-------------------------------------------------------------------------------------------------
GoPrBreakFrame::GoPrBreakFrame(GoPrOpenglViewer &viewer, GoPrPlayer &player, QWidget *parent)
    : QFrame(parent)
    , mViewer(viewer)
    , mSettings("Gorilla Presenter", "Gorilla Presenter")
{
    setObjectName("breakFrame");
    setFrameShape(QFrame::StyledPanel);
    auto *layout = new QGridLayout(this);
    auto *title = new QLabel(tr("Break screen"));
    QFont font = title->font();
    font.setBold(true);
    title->setFont(font);
    layout->addWidget(title, 0, 0);
    auto *defaults = new QRadioButton(tr("My default"));
    defaults->setObjectName("defaultSource");
    mCommand = new QRadioButton(tr("Command line (read-only)"));
    mCommand->setObjectName("commandSource");
    layout->addWidget(defaults, 0, 1);
    layout->addWidget(mCommand, 0, 2);
    auto *preview = new QPushButton;
    GoPrIcons::apply(preview, GoPrIcons::Preview, tr("Preview"));
    mPreviewToggle = preview;
    preview->setObjectName("breakPreviewToggle");
    preview->setCheckable(true);
    layout->addWidget(preview, 0, 3, Qt::AlignRight);
    connect(preview, &QPushButton::toggled, this, [this, layout](bool enabled) {
        if (!enabled) {
            // Closing the preview releases its video sources and OpenGL resources.
            delete mPreview;
            mPreview = nullptr;
            return;
        }
        mPreview = new GoPrOpenglViewer;
        mPreview->setObjectName("breakPreview");
        mPreview->setFocusPolicy(Qt::NoFocus);
        // Reserve space for the controls on small laptop screens.
        const int height = screen()->availableGeometry().height() / 4;
        mPreview->setFixedSize(mViewer.size().scaled(width(), height, Qt::KeepAspectRatio));
        layout->addWidget(mPreview, 4, 0, 1, 5, Qt::AlignCenter);
        connect(mPreview, &GoPrOpenglViewer::viewerReady, this, &GoPrBreakFrame::updatePreview);
        connect(&mViewer, &GoPrOpenglViewer::slideColorChanged, mPreview, &GoPrOpenglViewer::toColor);
        mPreview->setPaused(true);
        mPreview->show();
    });
    connect(&viewer, &GoPrOpenglViewer::pausedChanged, this, [this, preview](bool paused) {
        // Snapshot only at the start of a break. Later edits stay off the projector.
        if (paused) {
            preview->setChecked(false);
            mViewer.setBreakScreen(mReady, mReadyColor);
        } else {
            mViewer.setBreakScreen({}, {});
        }
    });

    mColor = new QPushButton;
    mColor->setObjectName("breakColor");
    mColor->setToolTip(tr("Choose a background colour for breaks"));
    connect(&viewer, &GoPrOpenglViewer::slideColorChanged, this, &GoPrBreakFrame::updateColorButton);
    mResetColor = new QPushButton(tr("Use slide colour"));
    mResetColor->setObjectName("resetBreakColor");
    auto *colours = new QHBoxLayout;
    colours->addWidget(new QLabel(tr("Background")));
    colours->addWidget(mColor);
    colours->addWidget(mResetColor);
    colours->addStretch();
    layout->addLayout(colours, 2, 0, 1, 5);
    connect(mColor, &QPushButton::clicked, this, [this]() {
        const QColor initial = mDefaultColor.isValid() ? mDefaultColor : mViewer.slideColor();
        const QColor selected = QColorDialog::getColor(initial, this, tr("Break background"));
        if (selected.isValid()) {
            mDefaultColor = selected;
            apply();
        }
    });
    connect(mResetColor, &QPushButton::clicked, this, [this]() {
        mDefaultColor = QColor();
        apply();
    });

    mSelector = new QComboBox;
    mSelector->setObjectName("logoSelector");
    mSelector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    layout->addWidget(mSelector, 1, 0, 1, 2);
    auto *actions = new QHBoxLayout;
    mAdd = new QPushButton;
    GoPrIcons::apply(mAdd, GoPrIcons::Add, tr("Add logo"));
    mRemove = new QPushButton;
    GoPrIcons::apply(mRemove, GoPrIcons::Remove, tr("Remove"));
    actions->addWidget(mAdd);
    actions->addWidget(mRemove);
    layout->addLayout(actions, 1, 2, Qt::AlignLeft);
    mSave = new QPushButton;
    GoPrIcons::apply(mSave, GoPrIcons::SaveAs, tr("Save As…"));
    layout->addWidget(mSave, 1, 4);
    layout->setColumnStretch(3, 1);

    mFields = new QWidget;
    auto *fields = new QGridLayout(mFields);
    fields->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(mFields, 3, 0, 1, 5);
    auto addFile = [this, fields](int row, const QString &title, const QString &hint) {
        auto *edit = new QLineEdit;
        edit->setPlaceholderText(hint);
        edit->setClearButtonEnabled(true);
        auto *browse = new QPushButton(tr("Browse…"));
        fields->addWidget(new QLabel(title), row, 0);
        fields->addWidget(edit, row, 1, 1, 3);
        fields->addWidget(browse, row, 4);
        connect(edit, &QLineEdit::editingFinished, this, &GoPrBreakFrame::storeLogo);
        connect(browse, &QPushButton::clicked, this, [this, edit, title]() {
            const QString path = QFileDialog::getOpenFileName(this, title, edit->text(),
                tr("Images (*.png *.jpg *.jpeg);;All files (*)"));
            if (!path.isEmpty()) {
                edit->setText(path);
                storeLogo();
            }
        });
        return edit;
    };
    mFront = addFile(0, tr("Front"), tr("Choose a PNG image or enter a stream:// source"));
    mFront->setObjectName("logoFront");
    mBack = addFile(1, tr("Back"), tr("Leave empty to mirror the front image"));
    mBack->setObjectName("logoBack");

    fields->addWidget(new QLabel(tr("Position")), 2, 0);
    fields->addWidget(new QLabel(tr("Rotation (°/s)")), 3, 0);
    fields->addWidget(new QLabel(tr("Scale")), 4, 0);
    auto number = [this](double minimum, double maximum, double step) {
        auto *box = new QDoubleSpinBox;
        box->setRange(minimum, maximum);
        box->setDecimals(3);
        box->setSingleStep(step);
        box->setKeyboardTracking(false);
        connect(box, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, &GoPrBreakFrame::storeLogo);
        return box;
    };
    // Allow positions and sizes far beyond the initial view. Half a turn
    // per tick is the largest unambiguous angular step.
    constexpr double sceneLimit = 10000;
    constexpr double speedLimit = 180 * ticksPerSecond;
    for (int i = 0; i < 3; ++i) {
        const QString axis = QString("XYZ").mid(i, 1);
        mPosition[i] = number(-sceneLimit, sceneLimit, 0.1);
        mSpin[i] = number(-speedLimit, speedLimit, 1);
        mPosition[i]->setObjectName("position" + axis);
        mSpin[i]->setObjectName("rotation" + axis);
        for (auto *box : {mPosition[i], mSpin[i]})
            box->setPrefix(axis + "  ");
        fields->addWidget(mPosition[i], 2, i + 1);
        fields->addWidget(mSpin[i], 3, i + 1);
    }
    mScale = number(0.001, sceneLimit, 0.1);
    mScale->setObjectName("logoScale");
    fields->addWidget(mScale, 4, 1);
    fields->addWidget(new QLabel(tr("Use Z below −1 to keep the logo in front of the camera during a break.")), 4, 2, 1, 3);
    mStatus = new QLabel;
    mStatus->setTextFormat(Qt::PlainText);
    mStatus->setWordWrap(true);
    layout->addWidget(mStatus, 5, 0, 1, 5);

    connect(mSelector, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &GoPrBreakFrame::showLogo);
    connect(mAdd, &QPushButton::clicked, this, [this]() {
        mDefaults.append(GoPrBreakProfile::newLogo());
        selectSource();
        mSelector->setCurrentIndex(mDefaults.size() - 1);
        mFront->setFocus();
    });
    connect(mRemove, &QPushButton::clicked, this, [this]() {
        mDefaults.removeAt(mSelector->currentIndex());
        selectSource();
    });
    connect(mSave, &QPushButton::clicked, this, &GoPrBreakFrame::saveAs);
    const auto saved = QJsonDocument::fromJson(mSettings.value(settingsKey).toByteArray()).object();
    mDefaults = saved.value("logos").toArray();
    mDefaultColor = QColor(saved.value("background").toString());
    readArguments();
    mCommand->setEnabled(!mArguments.isEmpty() || mArgumentColor.isValid());
    (mCommand->isEnabled() ? mCommand : defaults)->setChecked(true);
    connect(mCommand, &QRadioButton::toggled, this, &GoPrBreakFrame::selectSource);
    const auto refreshDeck = [this, &player]() {
        const auto *deck = player.presentation();
        const auto path = deck ? deck->url() : QString();
        const auto settings = deck ? deck->attribute("break-screen", QVariant()) : QVariant();
        const auto overlay = QJsonObject::fromVariantMap(settings.toMap());
        if (mDeckPath == path && mOverlay == overlay)
            return;
        mDeckPath = path;
        mOverlay = overlay;
        apply();
    };
    connect(&player, &GoPrPlayer::currentPresentationChanged, this, refreshDeck);
    // The first deck and live reloads also arrive via currentSlideChanged.
    connect(&player, QOverload<>::of(&GoPrPlayer::currentSlideChanged), this, refreshDeck);
    connect(&viewer, &GoPrOpenglViewer::viewerReady, this, &GoPrBreakFrame::apply);
    selectSource();
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::readArguments()
{
    const QString option = "--logo=";
    for (const QString &arg : qApp->arguments()) {
        if (!arg.startsWith(option))
            continue;
        const QString path = arg.mid(option.size());
        if (!path.isEmpty())
            mArgumentFiles.append(QFileInfo(path).absoluteFilePath());
        QFile file(path);
        QJsonParseError error;
        const bool opened = file.open(QIODevice::ReadOnly);
        const auto object = opened ? QJsonDocument::fromJson(file.readAll(), &error).object() : QJsonObject();
        const auto entries = object.value("logos").toArray();
        const QColor color(object.value("background").toString());
        if (entries.isEmpty() && !color.isValid()) {
            const QString detail = !opened ? file.errorString() :
                error.error != QJsonParseError::NoError ? error.errorString() : tr("Expected logos or a background colour.");
            QMessageBox::warning(this, tr("Break screen"), path + "\n" + detail);
            continue;
        }
        if (color.isValid())
            mArgumentColor = color;
        for (const auto &entry : entries) {
            auto logo = entry.toObject();
            for (const QString &key : {QString("front"), QString("back")})
                logo[key] = mediaPath(logo.value(key).toString(), path);
            mArguments.append(logo);
        }
    }
}

//-------------------------------------------------------------------------------------------------
const QJsonArray &GoPrBreakFrame::logos() const
{
    return mCommand->isChecked() ? mArguments : mDefaults;
}

QJsonArray GoPrBreakFrame::baseLogos() const
{
    return logos();
}

QColor GoPrBreakFrame::baseBackground() const
{
    return background();
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::selectSource()
{
    const QSignalBlocker blocker(mSelector);
    mSelector->clear();
    for (int i = 0; i < logos().size(); ++i)
        mSelector->addItem(tr("Logo %1").arg(i + 1));
    mAdd->setEnabled(!mCommand->isChecked());
    mRemove->setEnabled(mAdd->isEnabled() && !mDefaults.isEmpty());
    showLogo(mSelector->currentIndex());
    apply();
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::showLogo(int index)
{
    const bool editable = !mCommand->isChecked();
    mFields->setEnabled(editable && index >= 0);
    const auto entry = index < 0 ? QJsonObject() : logos().at(index).toObject();
    mFront->setText(entry.value("front").toString());
    mBack->setText(entry.value("back").toString());
    const QSignalBlocker blocker(mScale);
    mScale->setValue(entry.contains("scale") ? entry.value("scale").toVariant().toDouble() : 1.0);
    GoPrLogo logo;
    logo.posByString(entry.value("pos").toString());
    logo.spinByString(entry.value("spin").toString());
    for (int i = 0; i < 3; ++i) {
        const QSignalBlocker positionBlocker(mPosition[i]);
        const QSignalBlocker spinBlocker(mSpin[i]);
        mPosition[i]->setValue(logo.pos[i]);
        mSpin[i]->setValue(logo.spin[i] * ticksPerSecond);
    }
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::storeLogo()
{
    const int index = mSelector->currentIndex();
    if (index < 0 || mCommand->isChecked())
        return;
    QStringList pos;
    QStringList spin;
    for (int i = 0; i < 3; ++i) {
        pos << QString::number(mPosition[i]->value());
        spin << QString::number(mSpin[i]->value() / ticksPerSecond);
    }
    const QJsonObject entry{{"front", mediaPath(mFront->text().trimmed())},
                            {"back", mediaPath(mBack->text().trimmed())},
                            {"pos", pos.join(',')}, {"spin", spin.join(',')},
                            {"scale", mScale->value()}};
    if (entry != mDefaults.at(index).toObject()) {
        mDefaults.replace(index, entry);
        apply();
    }
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::apply()
{
    const bool command = mCommand->isChecked();
    QString status = command ? mArgumentFiles.join(", ") : tr("Changes are saved automatically and shown on the projector at the next pause.");
    if (!command) {
        const QByteArray data = configuration(mDefaults, mDefaultColor);
        if (data != mSettings.value(settingsKey).toByteArray()) {
            mSettings.setValue(settingsKey, data);
            mSettings.sync();
        }
        if (mDefaults.isEmpty() && !mDefaultColor.isValid())
            status = tr("Click + to add a logo to the break screen.");
        if (mSettings.status() != QSettings::NoError)
            status = tr("Could not save the default animation. Check your settings directory.");
    }
    const auto validate = [this](const QJsonArray &entries, QString &message) {
        QJsonArray ready;
        for (int i = 0; i < entries.size(); ++i) {
            const auto entry = entries.at(i).toObject();
            const QString front = entry.value("front").toString();
            const QString back = entry.value("back").toString();
            const auto usable = [](const QString &path) {
                return path.startsWith("stream://") ? path.size() > QString("stream://").size()
                                                    : QImageReader(path).canRead();
            };
            if (entry.value("pos").toString().split(',').size() != 3 ||
                (entry.contains("scale") && entry.value("scale").toVariant().toDouble() == 0)) {
                message = tr("Logo %1 needs an X,Y,Z position and a non-zero scale.").arg(i + 1);
                continue;
            }
#ifndef WITH_OPENCV
            if (front.startsWith("stream://") || back.startsWith("stream://"))
                message = tr("Video and camera sources need a build with OpenCV.");
#endif
            if (front.isEmpty() || !usable(front) || (!back.isEmpty() && !usable(back))) {
                message = tr("Logo %1: choose a readable front and optional back image.").arg(i + 1);
                continue;
            }
            ready.append(entry);
        }
        return ready;
    };

    // Saving and editing always refer to the base. Only preview and playback
    // use the merged profile, so switching decks cannot leak into QSettings.
    const auto base = validate(logos(), status);
    mReady = base;
    mReadyColor = background();
    if (!mOverlay.isEmpty()) {
        GoPrBreakProfile::Overlay profile{logos(), mReadyColor};
        profile.apply(mOverlay, mDeckPath);
        mReadyColor = profile.background;
        QString detail = profile.invalid
            ? tr("Some break settings in the presentation are invalid and were ignored.")
            : tr("Presentation overrides active. Controls and Save As refer to the base profile.");
        mReady = validate(profile.logos, detail);
        if (mSettings.status() == QSettings::NoError)
            status = detail;
    }
    mStatus->setText(status);
    const QColor color = background();
    updateColorButton();
    mColor->setEnabled(!command);
    mResetColor->setEnabled(!command && color.isValid());
    mSave->setEnabled(!command && (color.isValid() || !base.isEmpty()) && base.size() == mDefaults.size());
    updatePreview();
}

//-------------------------------------------------------------------------------------------------
QColor GoPrBreakFrame::background() const
{
    return mCommand->isChecked() ? mArgumentColor : mDefaultColor;
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::updateColorButton()
{
    const QColor color = background();
    QPixmap swatch(mColor->iconSize());
    swatch.fill(color.isValid() ? color : mViewer.slideColor());
    mColor->setIcon(QIcon(swatch));
    mColor->setText(color.isValid() ? color.name() : tr("Slide colour"));
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::updatePreview()
{
    if (!mPreview || !mPreview->isValid())
        return;
    mPreview->toColor(mViewer.slideColor());
    mPreview->setBreakScreen(mReady, mReadyColor);
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::saveAs()
{
    // Let the dialog append the extension before it checks for overwrites.
    QFileDialog dialog(this, tr("Save break animation"), {}, tr("JSON files (*.json)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("json");
    if (dialog.exec() != QDialog::Accepted)
        return;
    const QString path = dialog.selectedFiles().first();
    for (const QString &source : mArgumentFiles) {
        if (QFileInfo(source) == QFileInfo(path)) {
            QMessageBox::warning(this, tr("Save break animation"), tr("The command-line file is read-only."));
            return;
        }
    }
    QSaveFile file(path);
    const QByteArray data = configuration(mDefaults, mDefaultColor);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        QMessageBox::warning(this, tr("Save break animation"), file.errorString());
}

//-------------------------------------------------------------------------------------------------
void GoPrBreakFrame::hideEvent(QHideEvent *event)
{
    // A hidden settings page must not keep a preview stream running.
    mPreviewToggle->setChecked(false);
    QFrame::hideEvent(event);
}
