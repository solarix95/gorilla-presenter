#include "goprdecktools.h"
#include "goprfilesource.h"
#include "goprplayer.h"
#include "goprstandardrenderer.h"
#include "goprtextdocument.h"
#include "streams/goprimagestream.h"
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFontInfo>
#include <QTextList>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QUuid>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QTextEdit>
#include <QToolBar>

namespace {
class FormattingBar : public QToolBar
{
public:
    explicit FormattingBar(QTextEdit *editor)
        : mEditor(editor)
    {
        mFamily->setToolTip(tr("Font family"));
        mFamily->setAccessibleName(mFamily->toolTip());
        mFamily->setEditable(false);
        addWidget(mFamily);
        mSize->setSuffix(tr(" pt"));
        mSize->setToolTip(tr("Font size"));
        mSize->setAccessibleName(mSize->toolTip());
        // Support fractional point sizes and large headings without applying
        // the intermediate digits of a typed size to the selection.
        mSize->setDecimals(1);
        mSize->setRange(0.5, 999);
        mSize->setKeyboardTracking(false);
        addWidget(mSize);
        connect(mFamily, &QComboBox::activated, this, [this]() {
            QTextCharFormat format;
            format.setFontFamilies({mFamily->currentFont().family()});
            mEditor->mergeCurrentCharFormat(format);
            mEditor->setFocus();
        });
        connect(mSize, &QDoubleSpinBox::valueChanged, editor, &QTextEdit::setFontPointSize);

        addSeparator();
        mBold = addAction(tr("Bold"));
        mItalic = addAction(tr("Italic"));
        mUnderline = addAction(tr("Underline"));
        mBold->setShortcut(QKeySequence::Bold);
        mItalic->setShortcut(QKeySequence::Italic);
        mUnderline->setShortcut(QKeySequence::Underline);
        connect(mBold, &QAction::triggered, this, [editor](bool on) {
            editor->setFontWeight(on ? QFont::Bold : QFont::Normal);
        });
        connect(mItalic, &QAction::triggered, editor, &QTextEdit::setFontItalic);
        connect(mUnderline, &QAction::triggered, editor, &QTextEdit::setFontUnderline);
        addAction(tr("Text colour…"), editor, [editor]() {
            const auto colour = QColorDialog::getColor(editor->textColor(), editor);
            if (colour.isValid())
                editor->setTextColor(colour);
        });

        addSeparator();
        mAlignment->setToolTip(tr("Paragraph alignment"));
        mAlignment->setAccessibleName(mAlignment->toolTip());
        mAlignment->addItem(tr("Left"), int(Qt::AlignLeft));
        mAlignment->addItem(tr("Centre"), int(Qt::AlignHCenter));
        mAlignment->addItem(tr("Right"), int(Qt::AlignRight));
        mAlignment->addItem(tr("Justify"), int(Qt::AlignJustify));
        addWidget(mAlignment);
        connect(mAlignment, &QComboBox::activated, this, [this]() {
            mEditor->setAlignment(Qt::Alignment(mAlignment->currentData().toInt()));
            mEditor->setFocus();
        });
        mBullets = addAction(tr("• Bullets"));
        mNumbers = addAction(tr("1. Numbering"));
        for (auto *action : {mBold, mItalic, mUnderline, mBullets, mNumbers})
            action->setCheckable(true);
        connect(mBullets, &QAction::triggered, this, [this](bool on) {
            setList(QTextListFormat::ListDisc, on);
        });
        connect(mNumbers, &QAction::triggered, this, [this](bool on) {
            setList(QTextListFormat::ListDecimal, on);
        });

        connect(editor, &QTextEdit::currentCharFormatChanged, this, &FormattingBar::sync);
        connect(editor, &QTextEdit::cursorPositionChanged, this, &FormattingBar::sync);
        connect(editor, &QTextEdit::selectionChanged, this, &FormattingBar::sync);
        connect(editor, &QTextEdit::textChanged, this, &FormattingBar::sync);
        sync();
    }

private:
    void setList(QTextListFormat::Style style, bool enabled)
    {
        auto cursor = mEditor->textCursor();
        cursor.beginEditBlock();
        if (enabled) {
            QTextListFormat format;
            format.setStyle(style);
            // Switching style should not add another nesting level.
            const auto *list = cursor.currentList();
            format.setIndent(list ? list->format().indent() : 1);
            cursor.createList(format);
        } else {
            // Merging a format cannot clear the list association. Replace each
            // selected block's format while preserving alignment and indentation.
            auto block = cursor.document()->findBlock(cursor.selectionStart());
            const auto last = cursor.document()->findBlock(cursor.selectionEnd());
            while (block.isValid()) {
                if (block.textList()) {
                    auto format = block.blockFormat();
                    format.setObjectIndex(-1);
                    QTextCursor(block).setBlockFormat(format);
                }
                if (block == last)
                    break;
                block = block.next();
            }
        }
        cursor.endEditBlock();
        mEditor->setFocus();
        sync();
    }

    void sync()
    {
        auto cursor = mEditor->textCursor();
        // A backwards selection leaves the cursor just before the selected text.
        const bool selected = cursor.hasSelection();
        if (selected)
            cursor.setPosition(cursor.selectionEnd());
        const auto format = selected ? cursor.charFormat() : mEditor->currentCharFormat();
        const QSignalBlocker blockSize(mSize);
        mFamily->setCurrentFont(format.font());
        mSize->setValue(QFontInfo(format.font()).pointSizeF());
        mBold->setChecked(format.fontWeight() >= QFont::Bold);
        mItalic->setChecked(format.fontItalic());
        mUnderline->setChecked(format.fontUnderline());
        const auto alignment = cursor.blockFormat().alignment() & Qt::AlignHorizontal_Mask;
        mAlignment->setCurrentIndex(qMax(0, mAlignment->findData(int(alignment))));
        const auto *list = cursor.currentList();
        mBullets->setChecked(list && list->format().style() == QTextListFormat::ListDisc);
        mNumbers->setChecked(list && list->format().style() == QTextListFormat::ListDecimal);
    }

    QTextEdit *mEditor;
    QFontComboBox *mFamily = new QFontComboBox;
    QDoubleSpinBox *mSize = new QDoubleSpinBox;
    QComboBox *mAlignment = new QComboBox;
    QAction *mBold;
    QAction *mItalic;
    QAction *mUnderline;
    QAction *mBullets;
    QAction *mNumbers;
};

//-------------------------------------------------------------------------------------------------
class SlidePreview : public QWidget
{
public:
    QImage image;
    QJsonArray pictures;
    QComboBox *selector = new QComboBox;
    QSpinBox *widthPercent = new QSpinBox;
    QPushButton *remove = new QPushButton(tr("Remove"));
    QMap<QString, QString> addedResources;
    QTimer redraw;

    SlidePreview()
    {
        // Cap drag feedback at 30 fps to leave time for mouse events between full renders.
        constexpr int dragFramesPerSecond = 30;
        redraw.setInterval(1000 / dragFramesPerSecond);
        redraw.setSingleShot(true);
        // Keep long filenames from widening the dialog beyond the preview.
        constexpr int minimumNameCharacters = 10;
        selector->setMinimumContentsLength(minimumNameCharacters);
        selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        widthPercent->setRange(1, 100);
        widthPercent->setSuffix("%");
        widthPercent->setToolTip(tr("Image width as a percentage of slide width"));
        connect(selector, &QComboBox::currentIndexChanged, this, [this](int index) {
            const QSignalBlocker blocker(widthPercent);
            widthPercent->setEnabled(index >= 0);
            remove->setEnabled(index >= 0);
            setCursor(index >= 0 ? Qt::CrossCursor : Qt::ArrowCursor);
            if (index >= 0)
                widthPercent->setValue(qRound(pictures.at(index).toObject().value("width").toDouble() * 100));
        });
        connect(widthPercent, &QSpinBox::valueChanged, this, [this](int value) {
            const int index = selector->currentIndex();
            if (index < 0)
                return;
            auto picture = pictures.at(index).toObject();
            picture.insert("width", value / 100.0);
            pictures.replace(index, picture);
            redraw.start();
        });
        connect(remove, &QPushButton::clicked, this, [this]() {
            const int index = selector->currentIndex();
            addedResources.remove(pictures.at(index).toObject().value("src").toString());
            pictures.removeAt(index);
            selector->removeItem(index);
            redraw.start();
        });
    }

    void addPicture()
    {
        const auto fileName = QFileDialog::getOpenFileName(this, tr("Add image"), {},
                                                          tr("Images (*.png *.jpg *.jpeg)"));
        if (fileName.isEmpty())
            return;
        QFile file(fileName);
        const auto bytes = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        const auto picture = QImage::fromData(bytes);
        if (picture.isNull()) {
            QMessageBox::warning(this, tr("Add image"), tr("Could not read this image."));
            return;
        }
        // Unique keys prevent collisions with other slides and embedded resources.
        const auto name = QUuid::createUuid().toString(QUuid::WithoutBraces) + "/" + QFileInfo(fileName).fileName();
        addedResources.insert(name, QString::fromLatin1(bytes.toBase64()));
        // Leave room for text on either side of a newly inserted picture.
        constexpr double initialFraction = 0.5;
        const double aspectRatio = double(picture.width()) / picture.height();
        const double canvasRatio = double(image.width()) / qMax(1, image.height());
        const double width = initialFraction * qMin(1.0, aspectRatio / canvasRatio);
        pictures.append(QJsonObject{{"src", name}, {"x", 0.5}, {"y", 0.5}, {"width", width}});
        selector->addItem(QFileInfo(fileName).fileName());
        selector->setCurrentIndex(pictures.size() - 1);
        redraw.start();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target(), image);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            place(event->position());
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons() & Qt::LeftButton)
            place(event->position());
    }

private:
    QRectF target() const
    {
        QRectF area(QPointF(), image.size().scaled(size(), Qt::KeepAspectRatio));
        area.moveCenter(rect().center());
        return area;
    }

    void place(const QPointF &point)
    {
        const int index = selector->currentIndex();
        const auto area = target();
        if (index < 0 || area.isEmpty() || !area.contains(point))
            return;
        auto picture = pictures.at(index).toObject();
        picture.insert("x", (point.x() - area.left()) / area.width());
        picture.insert("y", (point.y() - area.top()) / area.height());
        pictures.replace(index, picture);
        if (!redraw.isActive())
            redraw.start();
    }
};
}

//-------------------------------------------------------------------------------------------------
void GoPrDeckTools::editSlide(const GoPrPresentation &deck)
{
    const QString path = deck.url();
    // An unopened deck has no playback position yet.
    const int position = qMax(0, deck.currentSlide());
    const auto warn = [this](const QString &text) {
        QMessageBox::warning(this, tr("Edit slide"), text);
    };

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return warn(file.errorString());
    const auto data = file.readAll();
    GoPrPresentation draft(new GoPrFileSource(path));
    if (!draft.fromJson(data))
        return warn(draft.lastError());
    if (position >= draft.slideCount())
        return warn(tr("The saved deck has changed. Reload it before editing."));
    if (!GoPrImageStream::source(draft.slideString(position, "background").toString()).isEmpty())
        return warn(tr("Select a static slide to edit."));

    auto root = QJsonDocument::fromJson(data).object();
    auto slides = root.value("slides").toArray();
    // Each reveal is a playback position, but all steps share one JSON object.
    int index = position;
    for (int i = 0; i < position; ++i) {
        if (draft.slideString(i + 1, "_visibleFragments").toInt() > 0)
            --index;
    }
    const auto original = slides.at(index).toObject();
    const int step = draft.slideString(position, "_visibleFragments").toInt();
    QString content = draft.slideString(position, "markdown").toString();
    const bool markdown = !content.isEmpty();
    if (!markdown)
        content = draft.slideString(position, "html").toString();
    if ((markdown && !content.contains('\n') && content.endsWith(".md", Qt::CaseInsensitive))
        || (!markdown && content.endsWith(".html", Qt::CaseInsensitive))) {
        content = draft.resourceContent(content, false);
        if (content.isEmpty())
            return warn(tr("Cannot load the external text file."));
    }

    QDialog dialog(window());
    dialog.setWindowTitle(tr("Edit slide %1 — %2").arg(position + 1).arg(deck.title()));
    dialog.resize(960, 620);
    auto *layout = new QGridLayout(&dialog);
    auto *editor = new QTextEdit;
    auto *document = new GoPrTextDocument(draft);
    document->setParent(editor);
    document->setDefaultStyleSheet(draft.slideString(position, "htmlstyle").toString());
    editor->setDocument(document);
    editor->setAcceptRichText(!markdown);
    if (markdown)
        editor->setPlainText(content);
    else
        editor->setHtml(content);
    const auto baseText = [editor, markdown]() {
        return markdown ? editor->toPlainText() : editor->toHtml();
    };
    const QString initialText = baseText();
    auto *tools = new FormattingBar(editor);
    auto fragments = original.value("reveal").toArray();
    auto *part = new QComboBox;
    auto *fragment = new QPlainTextEdit;
    fragment->setPlaceholderText(tr("HTML fragment for this reveal"));
    auto *addStep = new QPushButton(tr("Add reveal"));
    auto *removeStep = new QPushButton(tr("Remove reveal"));
    auto *parts = new QHBoxLayout;
    parts->addWidget(part, 1);
    parts->addWidget(addStep);
    parts->addWidget(removeStep);
    auto *notes = new QPlainTextEdit;
    const QString initialNotes = draft.slideString(position, "notes").toString();
    notes->setPlainText(initialNotes);
    auto *preview = new SlidePreview;
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton(tr("Save as…"), QDialogButtonBox::AcceptRole);
    preview->pictures = original.value("images").toArray();
    auto *addPicture = new QPushButton(tr("Add image…"));
    auto *imageTools = new QHBoxLayout;
    imageTools->addWidget(addPicture);
    imageTools->addWidget(preview->selector, 1);
    imageTools->addWidget(preview->widthPercent);
    imageTools->addWidget(preview->remove);
    preview->widthPercent->setEnabled(false);
    preview->remove->setEnabled(false);
    for (const auto &entry : preview->pictures)
        preview->selector->addItem(QFileInfo(entry.toObject().value("src").toString()).fileName());
    connect(addPicture, &QPushButton::clicked, preview, &SlidePreview::addPicture);
    layout->addLayout(parts, 0, 0);
    layout->addLayout(imageTools, 0, 1);
    layout->addWidget(tools, 1, 0, 1, 2);
    preview->setToolTip(tr("Click or drag to position the selected image"));
    layout->addWidget(editor, 2, 0);
    layout->addWidget(fragment, 2, 0);
    layout->addWidget(preview, 2, 1);
    layout->addWidget(new QLabel(tr("Speaker notes")), 3, 0, 1, 2);
    layout->addWidget(notes, 4, 0, 1, 2);
    layout->addWidget(buttons, 5, 0, 1, 2);
    layout->setColumnStretch(0, 1);
    layout->setColumnStretch(1, 1);
    layout->setRowStretch(2, 3);
    layout->setRowStretch(4, 1);

    const auto editedSlide = [&]() {
        auto slide = original;
        // Leave external references and original markup intact for notes-only edits.
        if (baseText() != initialText)
            slide.insert(markdown ? "markdown" : "html", baseText());
        if (fragments != original.value("reveal").toArray())
            slide.insert("reveal", fragments);
        if (preview->pictures != original.value("images").toArray())
            slide.insert("images", preview->pictures);
        if (notes->toPlainText() != initialNotes)
            slide.insert("notes", notes->toPlainText());
        return slide;
    };
    const auto snapshotRoot = [&]() {
        auto snapshot = root;
        if (!preview->addedResources.isEmpty()) {
            auto resources = root.value("resources").toArray();
            for (auto it = preview->addedResources.cbegin(); it != preview->addedResources.cend(); ++it)
                resources.append(QJsonObject{{"name", it.key()}, {"content", it.value()}});
            snapshot.insert("resources", resources);
        }
        return snapshot;
    };
    const auto render = [&]() {
        auto snapshot = snapshotRoot();
        snapshot.insert("slides", QJsonArray{editedSlide()});
        draft.fromVariant(snapshot.toVariantMap());
        GoPrStandardRenderer renderer;
        preview->image = renderer.render(draft, part->currentIndex());
        preview->update();
    };
    // Coalesce keystrokes before rendering a full-resolution slide.
    QTimer delay;
    delay.setSingleShot(true);
    delay.setInterval(150);
    connect(editor, &QTextEdit::textChanged, &delay, [&delay]() { delay.start(); });
    connect(&delay, &QTimer::timeout, &dialog, render);
    connect(&preview->redraw, &QTimer::timeout, &dialog, render);
    connect(fragment, &QPlainTextEdit::textChanged, &delay, [&]() {
        const int row = part->currentIndex() - 1;
        if (row >= 0) {
            fragments.replace(row, fragment->toPlainText());
            delay.start();
        }
    });
    const auto selectPart = [&](int row) {
        editor->setVisible(row == 0);
        tools->setVisible(row == 0 && !markdown);
        fragment->setVisible(row > 0);
        removeStep->setEnabled(row > 0);
        if (row > 0) {
            const QSignalBlocker blocker(fragment);
            fragment->setPlainText(fragments.at(row - 1).toString());
        }
        render();
    };
    const auto rebuildParts = [&](int row) {
        const QSignalBlocker blocker(part);
        part->clear();
        part->addItem(markdown ? tr("Base · Markdown") : tr("Base · HTML"));
        for (int i = 0; i < fragments.size(); ++i)
            part->addItem(tr("Reveal %1 · HTML").arg(i + 1));
        part->setCurrentIndex(row);
        selectPart(row);
    };
    connect(part, &QComboBox::currentIndexChanged, &dialog, selectPart);
    connect(addStep, &QPushButton::clicked, &dialog, [&]() {
        fragments.append(QString());
        rebuildParts(fragments.size());
        fragment->setFocus();
    });
    connect(removeStep, &QPushButton::clicked, &dialog, [&]() {
        const int row = part->currentIndex();
        fragments.removeAt(row - 1);
        rebuildParts(row - 1);
    });
    rebuildParts(step);
    // Start typing in the visible text field instead of searching the part selector.
    if (step == 0)
        editor->setFocus();
    else
        fragment->setFocus();

    QString savedPath;
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
        QFileDialog save(&dialog, tr("Save presentation as"), QFileInfo(path).absolutePath(),
                         tr("Presentation (*.json)"));
        save.setAcceptMode(QFileDialog::AcceptSave);
        save.setDefaultSuffix("json");
        if (!save.exec())
            return;
        const QString target = save.selectedFiles().first();
        if (QFileInfo(target) == QFileInfo(path)) {
            QMessageBox::warning(&dialog, tr("Save presentation"), tr("Choose a new file for the edited copy."));
            return;
        }
        auto snapshot = snapshotRoot();
        slides.replace(index, editedSlide());
        snapshot.insert("slides", slides);
        const auto json = QJsonDocument(snapshot).toJson();
        QSaveFile output(target);
        if (!output.open(QIODevice::WriteOnly) || output.write(json) != json.size() || !output.commit()) {
            QMessageBox::warning(&dialog, tr("Save presentation"), output.errorString());
            return;
        }
        savedPath = target;
        dialog.accept();
    });
    if (dialog.exec() == QDialog::Accepted) {
        const auto choice = QMessageBox::question(this, tr("Presentation saved"),
            tr("Add the saved copy to Presentations? The projected deck will stay active."));
        if (choice == QMessageBox::Yes)
            emit addCopy(savedPath);
    }
}
