#include "goprdecktools.h"
#include "goprfilesource.h"
#include "gopraiprovider.h"
#include "gopreditordeck.h"
#include "goprplayer.h"
#include "goprstandardrenderer.h"
#include "streams/goprimagestream.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QPlainTextEdit>
#include <QPushButton>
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
        auto *deck = mPlayer.presentation(index.row());
        QMenu menu(&list);
        auto *edit = menu.addAction(tr("Edit slide…"));
        auto *ai = menu.addAction(tr("AI edit…"));
        menu.addSeparator();
        auto *bundle = menu.addAction(tr("Bundle JSON…"));
        auto *pdf = menu.addAction(tr("Export PDF…"));
        const auto *choice = menu.exec(pos);
        if (choice == edit)
            editSlide(*deck);
        else if (choice == ai)
            aiEdit(*deck);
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
            button->setToolTip(tr("Edit slide, AI edit, bundle or export"));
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

void GoPrDeckTools::setBreakFrame(GoPrBreakFrame *frame)
{
    mBreakFrame = frame;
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
void GoPrDeckTools::aiEdit(GoPrPresentation &deck)
{
    const QString path = deck.url();
    if (path.isEmpty() || path.startsWith(":/")) {
        QMessageBox::information(this, tr("AI edit"),
                                 tr("AI editing is available for saved local presentations only."));
        return;
    }

    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("AI edit"), input.errorString());
        return;
    }
    const QByteArray original = input.readAll();
    GoPrEditorDeck sourceDeck;
    if (!sourceDeck.load(original)) {
        QMessageBox::warning(this, tr("AI edit"), sourceDeck.errorString());
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("AI edit presentation"));
    dialog.setMinimumWidth(560);
    auto *form = new QFormLayout(&dialog);
    auto *provider = new QComboBox(&dialog);
    // Provider configuration, including its key source, lives in Settings.
    // Present it as one unambiguous provider choice instead of exposing the
    // configuration fields again in AI Edit.
    for (const GoPrAiKeySource source : {GoPrAiKeySource::LocalSettings,
                                         GoPrAiKeySource::SystemSettings}) {
        const auto configs = goPrAiProviderConfigs(source);
        for (const auto &config : configs) {
            QString label;
            if (config.provider.compare(QStringLiteral("openai"), Qt::CaseInsensitive) == 0)
                label = tr("OpenAI / ChatGPT");
            else if (config.provider.compare(QStringLiteral("anthropic"), Qt::CaseInsensitive) == 0
                     || config.provider.compare(QStringLiteral("claude"), Qt::CaseInsensitive) == 0)
                label = tr("Anthropic / Claude");
            else
                label = config.provider;
            label += source == GoPrAiKeySource::LocalSettings
                ? tr(" — local settings") : tr(" — system settings");
            provider->addItem(label, config.id);
            provider->setItemData(provider->count() - 1, static_cast<int>(source), Qt::UserRole + 1);
        }
    }
    auto *scope = new QComboBox(&dialog);
    scope->addItem(tr("Whole presentation"), false);
    scope->addItem(tr("Current slide only"), true);
    auto *instruction = new QPlainTextEdit(&dialog);
    instruction->setPlaceholderText(tr("Describe the changes to make to the presentation…"));
    instruction->setMinimumHeight(130);
    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto *generate = buttons->addButton(tr("Generate preview"), QDialogButtonBox::AcceptRole);
    form->addRow(tr("Provider"), provider);
    form->addRow(tr("Edit scope"), scope);
    form->addRow(tr("Instruction"), instruction);
    form->addRow(QString(), status);
    form->addRow(QString(), buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (provider->count() == 0) {
        status->setText(tr("No AI providers are configured. Add one in Settings first."));
        generate->setEnabled(false);
    }

    connect(generate, &QPushButton::clicked, &dialog, [&, generate]() {
        QString requestText = instruction->toPlainText().trimmed();
        if (requestText.isEmpty()) {
            status->setText(tr("Please enter an instruction."));
            instruction->setFocus();
            return;
        }
        const QString providerId = provider->currentData().toString();
        if (scope->currentData().toBool()) {
            const int current = deck.currentSlide();
            requestText += tr("\nOnly change the current slide (slide %1); preserve every other slide exactly.")
                .arg(current + 1);
        }
        const auto source = static_cast<GoPrAiKeySource>(provider->currentData(Qt::UserRole + 1).toInt());
        std::unique_ptr<GoPrAiProvider> owned = GoPrAiProviderFactory::create(providerId, source, nullptr);
        if (!owned) {
            status->setText(tr("This provider is not configured correctly. Check Settings."));
            return;
        }
        auto *ai = owned.release();
        ai->setParent(&dialog);
        generate->setEnabled(false);
        buttons->button(QDialogButtonBox::Cancel)->setEnabled(false);
        status->setText(tr("Contacting %1…").arg(ai->displayName()));
        connect(ai, &GoPrAiProvider::finished, &dialog, [&, ai](const GoPrAiResult &result) {
            ai->deleteLater();
            if (!result.ok) {
                generate->setEnabled(true);
                buttons->button(QDialogButtonBox::Cancel)->setEnabled(true);
                status->setText(tr("AI request failed: %1").arg(result.error));
                return;
            }
            const QByteArray generated = QJsonDocument(result.presentation).toJson(QJsonDocument::Indented);
            QDialog preview(&dialog);
            preview.setWindowTitle(tr("Review AI changes"));
            preview.setMinimumSize(900, 620);
            auto *previewLayout = new QVBoxLayout(&preview);
            auto *hint = new QLabel(tr("Review the complete presentation before applying it. The source file is rechecked before saving."), &preview);
            hint->setWordWrap(true);
            previewLayout->addWidget(hint);
            auto *columns = new QHBoxLayout;
            auto *before = new QPlainTextEdit(&preview);
            auto *after = new QPlainTextEdit(&preview);
            before->setReadOnly(true);
            after->setReadOnly(true);
            before->setPlainText(QString::fromUtf8(QJsonDocument::fromJson(original).toJson(QJsonDocument::Indented)));
            after->setPlainText(QString::fromUtf8(generated));
            columns->addWidget(before);
            columns->addWidget(after);
            previewLayout->addLayout(columns);
            auto *previewButtons = new QDialogButtonBox(QDialogButtonBox::Cancel, &preview);
            auto *apply = previewButtons->addButton(tr("Apply changes"), QDialogButtonBox::AcceptRole);
            previewLayout->addWidget(previewButtons);
            connect(previewButtons, &QDialogButtonBox::rejected, &preview, &QDialog::reject);
            connect(apply, &QPushButton::clicked, &preview, [&]() {
                QFile check(path);
                if (!check.open(QIODevice::ReadOnly) || check.readAll() != original) {
                    QMessageBox::warning(&preview, tr("Presentation changed"),
                                         tr("The presentation changed while AI was working. No changes were applied."));
                    return;
                }
                QSaveFile output(path);
                if (!output.open(QIODevice::WriteOnly) || output.write(generated) != generated.size()
                    || !output.commit()) {
                    QMessageBox::warning(&preview, tr("AI edit"), output.errorString());
                    return;
                }
                if (!deck.fromJson(generated)) {
                    QMessageBox::warning(&preview, tr("AI edit"), deck.lastError());
                    return;
                }
                preview.accept();
            });
            if (preview.exec() == QDialog::Accepted) {
                mStatus->setText(tr("AI changes applied."));
                mStatus->show();
                watchDeck();
                dialog.accept();
            } else {
                generate->setEnabled(true);
                buttons->button(QDialogButtonBox::Cancel)->setEnabled(true);
                status->setText(tr("Preview discarded. You can try another instruction."));
            }
        });
        GoPrAiRequest request;
        request.instruction = requestText;
        request.presentation = sourceDeck.snapshot();
        ai->edit(request);
    });
    dialog.exec();
}

//-------------------------------------------------------------------------------------------------
void GoPrDeckTools::aiCreate()
{
    QFile seedFile(QStringLiteral(":/demos/starter.json"));
    if (!seedFile.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("AI presentation"), seedFile.errorString());
        return;
    }
    GoPrEditorDeck seed;
    if (!seed.load(seedFile.readAll())) {
        QMessageBox::warning(this, tr("AI presentation"), seed.errorString());
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Create presentation with AI"));
    dialog.setMinimumWidth(560);
    auto *form = new QFormLayout(&dialog);
    auto *provider = new QComboBox(&dialog);
    for (const GoPrAiKeySource source : {GoPrAiKeySource::LocalSettings,
                                         GoPrAiKeySource::SystemSettings}) {
        for (const auto &config : goPrAiProviderConfigs(source)) {
            QString label;
            if (config.provider.compare(QStringLiteral("openai"), Qt::CaseInsensitive) == 0)
                label = tr("OpenAI / ChatGPT");
            else if (config.provider.compare(QStringLiteral("anthropic"), Qt::CaseInsensitive) == 0
                     || config.provider.compare(QStringLiteral("claude"), Qt::CaseInsensitive) == 0)
                label = tr("Anthropic / Claude");
            else
                label = config.provider;
            label += source == GoPrAiKeySource::LocalSettings
                ? tr(" — local settings") : tr(" — system settings");
            provider->addItem(label, config.id);
            provider->setItemData(provider->count() - 1, static_cast<int>(source), Qt::UserRole + 1);
        }
    }
    auto *instruction = new QPlainTextEdit(&dialog);
    instruction->setPlaceholderText(tr("Describe the presentation to create…"));
    instruction->setMinimumHeight(150);
    auto *status = new QLabel(&dialog);
    status->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto *generate = buttons->addButton(tr("Generate preview"), QDialogButtonBox::AcceptRole);
    form->addRow(tr("Provider"), provider);
    form->addRow(tr("Description"), instruction);
    form->addRow(QString(), status);
    form->addRow(QString(), buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (provider->count() == 0) {
        status->setText(tr("No AI providers are configured. Add one in Settings first."));
        generate->setEnabled(false);
    }

    connect(generate, &QPushButton::clicked, &dialog, [&, generate]() {
        const QString description = instruction->toPlainText().trimmed();
        if (description.isEmpty()) {
            status->setText(tr("Please describe the presentation first."));
            instruction->setFocus();
            return;
        }
        const QString providerId = provider->currentData().toString();
        const auto source = static_cast<GoPrAiKeySource>(provider->currentData(Qt::UserRole + 1).toInt());
        std::unique_ptr<GoPrAiProvider> owned =
            GoPrAiProviderFactory::create(providerId, source, nullptr);
        if (!owned) {
            status->setText(tr("This provider is not configured correctly. Check Settings."));
            return;
        }
        auto *ai = owned.release();
        ai->setParent(&dialog);
        generate->setEnabled(false);
        buttons->button(QDialogButtonBox::Cancel)->setEnabled(false);
        status->setText(tr("Contacting %1…").arg(ai->displayName()));
        connect(ai, &GoPrAiProvider::finished, &dialog, [&, ai](const GoPrAiResult &result) {
            ai->deleteLater();
            if (!result.ok) {
                generate->setEnabled(true);
                buttons->button(QDialogButtonBox::Cancel)->setEnabled(true);
                status->setText(tr("AI request failed: %1").arg(result.error));
                return;
            }
            const QByteArray generated = QJsonDocument(result.presentation).toJson(QJsonDocument::Indented);
            QDialog preview(&dialog);
            preview.setWindowTitle(tr("Review AI presentation"));
            preview.setMinimumSize(900, 620);
            auto *previewLayout = new QVBoxLayout(&preview);
            auto *hint = new QLabel(tr("Review the generated presentation. Nothing is saved until you confirm and choose a file."), &preview);
            hint->setWordWrap(true);
            previewLayout->addWidget(hint);
            auto *columns = new QHBoxLayout;
            auto *before = new QPlainTextEdit(&preview);
            auto *after = new QPlainTextEdit(&preview);
            before->setReadOnly(true);
            after->setReadOnly(true);
            before->setPlainText(QString::fromUtf8(QJsonDocument(seed.snapshot()).toJson(QJsonDocument::Indented)));
            after->setPlainText(QString::fromUtf8(generated));
            columns->addWidget(before);
            columns->addWidget(after);
            previewLayout->addLayout(columns);
            auto *previewButtons = new QDialogButtonBox(QDialogButtonBox::Cancel, &preview);
            auto *create = previewButtons->addButton(tr("Create presentation"), QDialogButtonBox::AcceptRole);
            previewLayout->addWidget(previewButtons);
            connect(previewButtons, &QDialogButtonBox::rejected, &preview, &QDialog::reject);
            connect(create, &QPushButton::clicked, &preview, [&]() {
                QFileDialog save(&preview, tr("Save AI presentation"), {},
                                 tr("Presentations (*.json)"));
                save.setAcceptMode(QFileDialog::AcceptSave);
                save.setDefaultSuffix(QStringLiteral("json"));
                if (!save.exec())
                    return;
                const QString path = save.selectedFiles().value(0);
                if (path.isEmpty())
                    return;
                QSaveFile output(path);
                if (!output.open(QIODevice::WriteOnly) || output.write(generated) != generated.size()
                    || !output.commit()) {
                    QMessageBox::warning(&preview, tr("AI presentation"), output.errorString());
                    return;
                }
                emit addPresentation(path);
                preview.accept();
            });
            if (preview.exec() == QDialog::Accepted) {
                mStatus->setText(tr("AI presentation created."));
                mStatus->show();
                dialog.accept();
            } else {
                generate->setEnabled(true);
                buttons->button(QDialogButtonBox::Cancel)->setEnabled(true);
                status->setText(tr("Preview discarded. You can try another description."));
            }
        });
        GoPrAiRequest request;
        request.instruction = QStringLiteral(
            "Create a complete Gorilla Presenter presentation from this description. "
            "Return only one valid Gorilla Presenter JSON object. Preserve the supplied "
            "settings and design structure unless the description asks otherwise. "
            "Use concise HTML slides and do not use external resources unless explicitly requested.\n\n")
            + description;
        request.presentation = seed.snapshot();
        ai->edit(request);
    });
    dialog.exec();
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
