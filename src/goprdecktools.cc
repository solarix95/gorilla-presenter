#include "goprdecktools.h"
#include "goprfilesource.h"
#include "goprplayer.h"
#include "goprstandardrenderer.h"
#include "streams/goprimagestream.h"
#include <QCheckBox>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPdfWriter>
#include <QMenu>
#include <QToolButton>
#include <QTableView>
#include <QVBoxLayout>
#include <QSaveFile>

namespace {
// Let the slide renderer discover resources, including images inside rich text.
// Existing embedded resources never reach the external file source.
class BundleSource : public GoPrFileSource
{
public:
    using GoPrFileSource::GoPrFileSource;

    QString content(const QString &name, bool binary) const override
    {
        const QString data = GoPrFileSource::content(name, binary);
        if (data.isEmpty())
            missing = name;
        else
            files.insert(name, data);
        return data;
    }

    mutable QMap<QString, QString> files;
    mutable QString missing;
};

bool writePdf(QIODevice &output, GoPrPresentation &deck, GoPrStandardRenderer &renderer)
{
    const QSize size = deck.attribute("size", QSize(800, 600));
    if (size.isEmpty())
        return false;

    QPdfWriter writer(&output);
    // Map one slide pixel to one PDF point without adding printer margins.
    writer.setResolution(72);
    writer.setPageSize(QPageSize(size, QString(), QPageSize::ExactMatch));
    writer.setPageMargins(QMarginsF());
    QPainter painter;
    if (!painter.begin(&writer))
        return false;
    for (int i = 0; i < deck.slideCount(); ++i) {
        if (i && !writer.newPage())
            return false;
        const auto image = renderer.render(deck, i);
        if (image.isNull())
            return false;
        painter.drawImage(QPoint(), image);
    }
    return painter.end();
}
}

//-------------------------------------------------------------------------------------------------
GoPrDeckTools::GoPrDeckTools(GoPrPlayer &player, QTableView &list)
    : mPlayer(player)
    , mLive(new QCheckBox(tr("Live reload")))
    , mStatus(new QLabel)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(mLive);
    layout->addWidget(mStatus);
    mStatus->setWordWrap(true);
    mStatus->setTextFormat(Qt::PlainText);
    mStatus->hide();

    const auto showMenu = [this, &list](const QModelIndex &index, const QPoint &pos) {
        if (!index.isValid() || !isEnabled())
            return;

        // The row under the pointer need not be the deck on the projector.
        const auto *deck = mPlayer.presentation(index.row());
        QMenu menu(&list);
        auto *edit = menu.addAction(tr("Edit slide…"));
        menu.addSeparator();
        auto *bundle = menu.addAction(tr("Bundle JSON…"));
        auto *pdf = menu.addAction(tr("Export PDF…"));
        const auto *choice = menu.exec(pos);
        if (choice == edit)
            editSlide(*deck);
        else if (choice == bundle || choice == pdf)
            exportDeck(deck->url(), choice == pdf);
    };
    list.setContextMenuPolicy(Qt::CustomContextMenu);
    connect(&list, &QTableView::customContextMenuRequested, this, [&list, showMenu](const QPoint &pos) {
        showMenu(list.indexAt(pos), list.viewport()->mapToGlobal(pos));
    });
    connect(list.model(), &QAbstractItemModel::rowsInserted, this,
            [&list, showMenu](const QModelIndex &, int first, int last) {
        for (int row = first; row <= last; ++row) {
            const QPersistentModelIndex index = list.model()->index(row, 3);
            auto *button = new QToolButton;
            button->setText("⋮");
            button->setToolTip(tr("Edit slide, bundle or export"));
            button->setAccessibleName(button->toolTip());
            list.setIndexWidget(index, button);
            connect(button, &QToolButton::clicked, button, [button, index, showMenu]() {
                showMenu(index, button->mapToGlobal(button->rect().bottomLeft()));
            });
        }
    });
    connect(mLive, &QCheckBox::toggled, this, &GoPrDeckTools::watchDeck);
    connect(&player, &GoPrPlayer::currentPresentationChanged, this, &GoPrDeckTools::watchDeck);
    connect(&player, QOverload<>::of(&GoPrPlayer::currentSlideChanged), this, [this]() {
        if (mPlayer.presentation())
            mLive->setEnabled(!mPlayer.presentation()->url().startsWith(":/"));
    });

    // Coalesce editor writes and give atomic replacements time to finish.
    mDelay.setSingleShot(true);
    mDelay.setInterval(350);
    connect(&mWatcher, &QFileSystemWatcher::fileChanged, this, [this]() { mDelay.start(); });
    connect(&mDelay, &QTimer::timeout, this, &GoPrDeckTools::reload);
}

//-------------------------------------------------------------------------------------------------
void GoPrDeckTools::watchDeck()
{
    mDelay.stop();
    mStatus->hide();
    if (!mWatcher.files().isEmpty())
        mWatcher.removePaths(mWatcher.files());
    const auto *deck = mPlayer.presentation();
    if (mLive->isChecked() && deck && !deck->url().startsWith(":/"))
        mDelay.start();
}

//-------------------------------------------------------------------------------------------------
void GoPrDeckTools::reload()
{
    auto *deck = mPlayer.presentation();
    if (!deck || !mLive->isChecked() || deck->url().startsWith(":/"))
        return;
    // Do not replace the return slide behind a break or camera feed.
    if (!isEnabled()) {
        mDelay.start();
        return;
    }

    QFile file(deck->url());
    // A rename drops the old file watch. Retry if the replacement is still missing.
    if (mWatcher.files().isEmpty() && !mWatcher.addPath(file.fileName())) {
        mStatus->setText(tr("Waiting for %1").arg(file.fileName()));
        mStatus->show();
        mDelay.start();
        return;
    }
    QString error;
    if (!file.open(QIODevice::ReadOnly))
        error = file.errorString();
    else if (!deck->fromJson(file.readAll()))
        error = deck->lastError();
    mStatus->setText(tr("Reload failed. %1").arg(error));
    mStatus->setVisible(!error.isEmpty());
}

//-------------------------------------------------------------------------------------------------
void GoPrDeckTools::exportDeck(const QString &path, bool pdf)
{
    const auto fail = [this](const QString &error) {
        QMessageBox::warning(this, tr("Export failed"), error);
    };

    // Export a separate snapshot of the saved JSON, preserving unexpanded reveals.
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly))
        return fail(input.errorString());
    const auto data = input.readAll();
    auto *source = new BundleSource(path);
    GoPrPresentation deck(source);
    if (!deck.fromJson(data))
        return fail(deck.lastError());
    for (int i = 0; i < deck.slideCount(); ++i) {
        if (!GoPrImageStream::source(deck.slideString(i, "background").toString()).isEmpty())
            return fail(tr("Slide %1 uses a stream. Export supports static slides only.").arg(i + 1));
    }

    QFileDialog dialog(this, pdf ? tr("Export PDF") : tr("Bundle JSON"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(pdf ? "pdf" : "json");
    dialog.setNameFilter(pdf ? tr("PDF (*.pdf)") : tr("Presentation (*.json)"));
    if (!dialog.exec())
        return;
    const QString name = dialog.selectedFiles().first();
    if (QFileInfo(name) == QFileInfo(path))
        return fail(tr("Choose a different file from the source presentation."));

    QSaveFile output(name);
    if (!output.open(QIODevice::WriteOnly))
        return fail(output.errorString());
    GoPrStandardRenderer renderer;
    if (pdf) {
        if (!writePdf(output, deck, renderer))
            return fail(tr("Could not render the PDF."));
    } else {
        for (int i = 0; i < deck.slideCount(); ++i)
            renderer.render(deck, i);
        if (!source->missing.isEmpty())
            return fail(tr("Missing or empty resource %1").arg(source->missing));

        auto root = QJsonDocument::fromJson(data).object();
        auto resources = root.value("resources").toArray();
        QStringList paths;
        for (auto it = source->files.cbegin(); it != source->files.cend(); ++it) {
            paths.append(QFileInfo(GoPrFileSource::findFile(it.key(), path)).absoluteFilePath());
            resources.append(QJsonObject{{"name", it.key()}, {"content", it.value()}});
        }
        if (!paths.isEmpty()) {
            QMessageBox confirm(QMessageBox::Question, tr("Bundle JSON"),
                                tr("Include these local files in the presentation?"),
                                QMessageBox::Yes | QMessageBox::No, this);
            confirm.setTextFormat(Qt::PlainText);
            confirm.setInformativeText(paths.join('\n'));
            confirm.setDefaultButton(QMessageBox::No);
            if (confirm.exec() != QMessageBox::Yes)
                return;
        }
        root.insert("resources", resources);
        const auto json = QJsonDocument(root).toJson();
        if (output.write(json) != json.size())
            return fail(output.errorString());
    }
    if (!source->missing.isEmpty())
        return fail(tr("Missing or empty resource %1").arg(source->missing));
    if (!output.commit())
        fail(output.errorString());
}
