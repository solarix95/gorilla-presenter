#include "goprdecktools.h"
#include "goprbreakframe.h"
#include "gopreditordeck.h"
#include "goprfilesource.h"
#include "goprbreakprofile.h"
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
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QUuid>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolBar>

namespace {
QPointF mousePosition(const QMouseEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->position();
#else
    return event->localPos();
#endif
}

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
        connect(mFamily, QOverload<int>::of(&QComboBox::activated), this, [this]() {
            QTextCharFormat format;
            format.setFontFamilies({mFamily->currentFont().family()});
            mEditor->mergeCurrentCharFormat(format);
            mEditor->setFocus();
        });
        connect(mSize, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                editor, &QTextEdit::setFontPointSize);

        addSeparator();
        mBold = addAction(tr("Bold"));
        mItalic = addAction(tr("Italic"));
        mUnderline = addAction(tr("Underline"));
        setObjectName("formattingToolbar");
        mBold->setObjectName("formatBold");
        mItalic->setObjectName("formatItalic");
        mUnderline->setObjectName("formatUnderline");
        mBold->setShortcut(QKeySequence::Bold);
        mItalic->setShortcut(QKeySequence::Italic);
        mUnderline->setShortcut(QKeySequence::Underline);
        connect(mBold, &QAction::triggered, this, [editor](bool on) {
            editor->setFontWeight(on ? QFont::Bold : QFont::Normal);
            // Clicking a toolbar action temporarily transfers focus away from
            // the text edit. Restore it so the selection and subsequent
            // keyboard input remain attached to the same document.
            editor->setFocus(Qt::OtherFocusReason);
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
        connect(mAlignment, QOverload<int>::of(&QComboBox::activated), this, [this]() {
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
        if (mSyncing)
            return;
        const QScopedValueRollback<bool> syncing(mSyncing, true);
        auto cursor = mEditor->textCursor();
        // A backwards selection leaves the cursor just before the selected text.
        const bool selected = cursor.hasSelection();
        if (selected)
            cursor.setPosition(cursor.selectionEnd());
        const auto format = selected ? cursor.charFormat() : mEditor->currentCharFormat();
        const QSignalBlocker blockFamily(mFamily);
        const QSignalBlocker blockSize(mSize);
        const QSignalBlocker blockAlignment(mAlignment);
        const QSignalBlocker blockBold(mBold);
        const QSignalBlocker blockItalic(mItalic);
        const QSignalBlocker blockUnderline(mUnderline);
        const QSignalBlocker blockBullets(mBullets);
        const QSignalBlocker blockNumbers(mNumbers);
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
    bool mSyncing = false;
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
        connect(selector, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int index) {
            const QSignalBlocker blocker(widthPercent);
            widthPercent->setEnabled(index >= 0);
            remove->setEnabled(index >= 0);
            setCursor(index >= 0 ? Qt::CrossCursor : Qt::ArrowCursor);
            if (index >= 0)
                widthPercent->setValue(qRound(pictures.at(index).toObject().value("width").toDouble() * 100));
        });
        connect(widthPercent, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int value) {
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
            place(mousePosition(event));
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons() & Qt::LeftButton)
            place(mousePosition(event));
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

// Full-deck editor.  Widget state is committed to GoPrEditorDeck whenever the
// selection changes, so navigation never discards an in-progress field.
class PresentationEditor : public QDialog
{
public:
    PresentationEditor(const QString &path, const QByteArray &data, int initialSlide, int initialReveal,
                       const QJsonArray &baseLogos, const QColor &baseBackground, QWidget *parent)
        : QDialog(parent)
        , mPath(path)
        , mDiskData(data)
        , mDraft(new GoPrFileSource(path))
    {
        if (!mDeck.load(data)) {
            mError = mDeck.errorString();
            return;
        }
        mDraft.fromJson(data);
        mBaseBreak.insert("logos", baseLogos);
        if (baseBackground.isValid())
            mBaseBreak.insert("background", baseBackground.name());
        buildUi();
        populateSlides();
        loadBreakOverride();
        loadSlide(qBound(0, initialSlide, mDeck.slideCount() - 1), initialReveal);
    }

    QString errorString() const { return mError; }
    QStringList savedCopies() const { return mCopies; }
    QString lastSavedPath() const { return mLastSavedPath; }
    QByteArray lastSavedData() const { return mLastSavedData; }

protected:
    void reject() override
    {
        storeCurrent();
        storeBreakLogo();
        if (confirmClose())
            QDialog::reject();
    }

    void closeEvent(QCloseEvent *event) override
    {
        storeCurrent();
        storeBreakLogo();
        if (confirmClose())
            event->accept();
        else
            event->ignore();
    }

private:
    struct BreakField {
        QString key;
        QCheckBox *overrideBox;
        QLineEdit *value;
    };

    void buildUi()
    {
        setWindowTitle(tr("Edit presentation — %1").arg(QFileInfo(mPath).fileName()));
        setObjectName("editorDialog");
        resize(1180, 720);
        auto *outer = new QGridLayout(this);
        mSlides = new QListWidget;
        mSlides->setObjectName("slideList");
        mSlides->setDragDropMode(QAbstractItemView::InternalMove);
        mSlides->setDefaultDropAction(Qt::MoveAction);
        mSlides->setMinimumWidth(180);
        outer->addWidget(mSlides, 0, 0);
        auto *slideActions = new QHBoxLayout;
        mAdd = new QPushButton(tr("Add"));
        mDuplicate = new QPushButton(tr("Duplicate"));
        mDelete = new QPushButton(tr("Delete"));
        mAdd->setObjectName("addSlide");
        mDuplicate->setObjectName("duplicateSlide");
        mDelete->setObjectName("deleteSlide");
        slideActions->addWidget(mAdd);
        slideActions->addWidget(mDuplicate);
        slideActions->addWidget(mDelete);
        outer->addLayout(slideActions, 1, 0);

        mTabs = new QTabWidget;
        mTabs->setObjectName("editorTabs");
        outer->addWidget(mTabs, 0, 1, 2, 1);
        outer->setColumnStretch(1, 1);
        buildSlideTab();
        buildBreakTab();

        mButtons = new QDialogButtonBox(QDialogButtonBox::Close);
        mSave = mButtons->addButton(tr("Save"), QDialogButtonBox::AcceptRole);
        mSaveAs = mButtons->addButton(tr("Save as…"), QDialogButtonBox::ActionRole);
        mSave->setObjectName("savePresentation");
        mSaveAs->setObjectName("savePresentationAs");
        outer->addWidget(mButtons, 2, 0, 1, 2);
        mSave->setEnabled(!mPath.startsWith(":/"));
        mSave->setToolTip(tr("Save the current presentation (Ctrl+S)"));
        mSaveAs->setToolTip(tr("Create a copy without changing the current presentation"));
        auto *shortcut = new QShortcut(QKeySequence::Save, this);
        connect(shortcut, &QShortcut::activated, this, &PresentationEditor::saveCurrent);
        connect(mSave, &QPushButton::clicked, this, &PresentationEditor::saveCurrent);
        connect(mSaveAs, &QPushButton::clicked, this, &PresentationEditor::saveAs);
        connect(mButtons, &QDialogButtonBox::rejected, this, &QDialog::close);

        connect(mSlides, &QListWidget::currentRowChanged, this, [this](int row) {
            if (mLoading || row < 0 || row == mCurrent)
                return;
            storeCurrent();
            loadSlide(row);
        });
        connect(mSlides->model(), &QAbstractItemModel::rowsAboutToBeMoved, this,
                [this]() { storeCurrent(); });
        connect(mSlides->model(), &QAbstractItemModel::rowsMoved, this,
                [this](const QModelIndex &, int first, int, const QModelIndex &, int destination) {
            const int target = destination > first ? destination - 1 : destination;
            mDeck.moveSlide(first, target);
            mCurrent = mSlides->currentRow();
            refreshSlideNames();
            updateTitle();
        });
        connect(mAdd, &QPushButton::clicked, this, [this]() {
            storeCurrent();
            const int row = mDeck.addSlide(mCurrent, QJsonObject{{"html", "<h1>New slide</h1>"}});
            mSlides->insertItem(row, QString());
            refreshSlideNames();
            mSlides->setCurrentRow(row);
        });
        connect(mDuplicate, &QPushButton::clicked, this, [this]() {
            storeCurrent();
            const int row = mDeck.duplicateSlide(mCurrent);
            if (row >= 0) {
                mSlides->insertItem(row, QString());
                refreshSlideNames();
                mSlides->setCurrentRow(row);
            }
        });
        connect(mDelete, &QPushButton::clicked, this, [this]() {
            if (mDeck.slideCount() <= 1)
                return;
            if (QMessageBox::question(this, tr("Delete slide"),
                                      tr("Delete this slide and all of its reveal steps?")) != QMessageBox::Yes)
                return;
            const int row = mCurrent;
            if (!mDeck.removeSlide(row))
                return;
            mLoading = true;
            delete mSlides->takeItem(row);
            mLoading = false;
            refreshSlideNames();
            loadSlide(qMin(row, mDeck.slideCount() - 1));
        });
    }

    void buildSlideTab()
    {
        auto *page = new QWidget;
        auto *layout = new QGridLayout(page);
        mEditor = new QTextEdit;
        mEditor->setObjectName("baseText");
        mDocument = new GoPrTextDocument(mDraft);
        mDocument->setParent(mEditor);
        mEditor->setDocument(mDocument);
        mTools = new FormattingBar(mEditor);
        mPart = new QComboBox;
        mPart->setObjectName("revealPart");
        mFragment = new QPlainTextEdit;
        mFragment->setObjectName("revealText");
        mFragment->setPlaceholderText(tr("HTML fragment for this reveal"));
        mAddStep = new QPushButton(tr("Add reveal"));
        mRemoveStep = new QPushButton(tr("Remove reveal"));
        mAddStep->setObjectName("addReveal");
        mRemoveStep->setObjectName("removeReveal");
        auto *parts = new QHBoxLayout;
        parts->addWidget(mPart, 1);
        parts->addWidget(mAddStep);
        parts->addWidget(mRemoveStep);
        layout->addLayout(parts, 0, 0);

        mPreview = new SlidePreview;
        mPreview->setToolTip(tr("Click or drag to position the selected image"));
        mAddPicture = new QPushButton(tr("Add image…"));
        auto *imageTools = new QHBoxLayout;
        imageTools->addWidget(mAddPicture);
        imageTools->addWidget(mPreview->selector, 1);
        imageTools->addWidget(mPreview->widthPercent);
        imageTools->addWidget(mPreview->remove);
        layout->addLayout(imageTools, 0, 1);
        layout->addWidget(mTools, 1, 0, 1, 2);
        layout->addWidget(mEditor, 2, 0);
        layout->addWidget(mFragment, 2, 0);
        layout->addWidget(mPreview, 2, 1);

        auto *backgrounds = new QHBoxLayout;
        backgrounds->addWidget(new QLabel(tr("Slide background")));
        mBackgroundButton = new QPushButton;
        mBackgroundButton->setObjectName("slideBackgroundValue");
        auto *colour = new QPushButton(tr("Colour…"));
        auto *image = new QPushButton(tr("Image…"));
        auto *inherit = new QPushButton(tr("Use deck default"));
        colour->setObjectName("slideBackgroundColour");
        image->setObjectName("slideBackgroundImage");
        inherit->setObjectName("resetSlideBackground");
        backgrounds->addWidget(mBackgroundButton);
        backgrounds->addWidget(colour);
        backgrounds->addWidget(image);
        backgrounds->addWidget(inherit);
        backgrounds->addStretch();
        layout->addLayout(backgrounds, 3, 0, 1, 2);
        layout->addWidget(new QLabel(tr("Speaker notes")), 4, 0, 1, 2);
        mNotes = new QPlainTextEdit;
        mNotes->setObjectName("speakerNotes");
        layout->addWidget(mNotes, 5, 0, 1, 2);
        layout->setColumnStretch(0, 1);
        layout->setColumnStretch(1, 1);
        layout->setRowStretch(2, 3);
        layout->setRowStretch(5, 1);
        mTabs->addTab(page, tr("Slides"));

        mDelay.setSingleShot(true);
        mDelay.setInterval(150);
        const auto changed = [this]() {
            if (!mLoading)
                mDelay.start();
        };
        connect(mEditor, &QTextEdit::textChanged, this, changed);
        connect(mNotes, &QPlainTextEdit::textChanged, this, changed);
        connect(mFragment, &QPlainTextEdit::textChanged, this, [this, changed]() {
            storeFragment();
            changed();
        });
        connect(&mDelay, &QTimer::timeout, this, [this]() { storeCurrent(); render(); });
        connect(&mPreview->redraw, &QTimer::timeout, this, [this]() { storeCurrent(); render(); });
        connect(mAddPicture, &QPushButton::clicked, mPreview, &SlidePreview::addPicture);
        connect(mPart, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this](int row) { selectPart(row); });
        connect(mAddStep, &QPushButton::clicked, this, [this]() {
            storeFragment();
            mFragments.append(QString());
            rebuildParts(mFragments.size());
            mFragment->setFocus();
            storeCurrent();
        });
        connect(mRemoveStep, &QPushButton::clicked, this, [this]() {
            const int row = mPart->currentIndex();
            if (row <= 0)
                return;
            mFragments.removeAt(row - 1);
            rebuildParts(row - 1);
            storeCurrent();
        });
        connect(colour, &QPushButton::clicked, this, [this]() {
            const QColor initial(mBackground);
            const QColor selected = QColorDialog::getColor(initial.isValid() ? initial : Qt::white,
                                                            this, tr("Slide background"));
            if (selected.isValid()) {
                mBackground = selected.name();
                updateContentReadOnly();
                updateBackgroundButton();
                storeCurrent();
                render();
            }
        });
        connect(image, &QPushButton::clicked, this, [this]() { chooseBackgroundImage(); });
        connect(inherit, &QPushButton::clicked, this, [this]() {
            mBackground.clear();
            updateContentReadOnly();
            updateBackgroundButton();
            storeCurrent();
            render();
        });
    }

    void buildBreakTab()
    {
        auto *page = new QWidget;
        auto *layout = new QGridLayout(page);
        auto *explanation = new QLabel(tr("Override individual values from your default break-screen profile. "
                                          "Untick a value to inherit it again."));
        explanation->setWordWrap(true);
        layout->addWidget(explanation, 0, 0, 1, 3);
        mBreakBackgroundOverride = new QCheckBox(tr("Override background"));
        mBreakBackgroundOverride->setObjectName("overrideBreakBackground");
        mBreakBackground = new QPushButton;
        mBreakBackground->setObjectName("breakBackgroundValue");
        auto *resetBackground = new QPushButton(tr("Revert"));
        resetBackground->setObjectName("resetBreakBackgroundOverride");
        layout->addWidget(mBreakBackgroundOverride, 1, 0);
        layout->addWidget(mBreakBackground, 1, 1);
        layout->addWidget(resetBackground, 1, 2);
        mBreakLogo = new QComboBox;
        mBreakLogo->setObjectName("breakLogoSelector");
        auto *addLogo = new QPushButton(tr("Add logo override"));
        auto *resetLogo = new QPushButton(tr("Revert logo"));
        layout->addWidget(mBreakLogo, 2, 0);
        layout->addWidget(addLogo, 2, 1);
        layout->addWidget(resetLogo, 2, 2);
        auto *form = new QGridLayout;
        const QList<QPair<QString, QString> > fields = {
            {"front", tr("Front image")}, {"back", tr("Back image")},
            {"pos", tr("Position (x,y,z)")}, {"spin", tr("Rotation (x,y,z)")},
            {"scale", tr("Scale")}};
        int row = 0;
        for (const auto &description : fields) {
            BreakField field{description.first, new QCheckBox(tr("Override")), new QLineEdit};
            field.overrideBox->setObjectName("overrideBreak_" + description.first);
            field.value->setObjectName("breakValue_" + description.first);
            form->addWidget(new QLabel(description.second), row, 0);
            form->addWidget(field.overrideBox, row, 1);
            form->addWidget(field.value, row, 2);
            connect(field.overrideBox, &QCheckBox::toggled, this, [this, row](bool enabled) {
                mBreakFields[row].value->setEnabled(enabled);
                if (!mLoading)
                    storeBreakLogo();
            });
            connect(field.value, &QLineEdit::editingFinished, this, &PresentationEditor::storeBreakLogo);
            mBreakFields.append(field);
            ++row;
        }
        layout->addLayout(form, 3, 0, 1, 3);
        layout->setColumnStretch(1, 1);
        layout->setRowStretch(4, 1);
        mTabs->addTab(page, tr("Break screen"));

        connect(mBreakLogo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this](int index) { showBreakLogo(index); });
        connect(mBreakBackgroundOverride, &QCheckBox::toggled, this, [this](bool enabled) {
            mBreakBackground->setEnabled(enabled);
            if (!mLoading) {
                if (!enabled)
                    mBreak.remove("background");
                else if (!QColor(mBreak.value("background").toString()).isValid())
                    mBreak.insert("background", inheritedBreakBackground().name());
                commitBreak();
                updateBreakBackground();
            }
        });
        connect(mBreakBackground, &QPushButton::clicked, this, [this]() {
            const QColor selected = QColorDialog::getColor(effectiveBreakBackground(), this,
                                                            tr("Break background"));
            if (selected.isValid()) {
                mBreak.insert("background", selected.name());
                commitBreak();
                updateBreakBackground();
            }
        });
        connect(resetBackground, &QPushButton::clicked, mBreakBackgroundOverride,
                [this]() { mBreakBackgroundOverride->setChecked(false); });
        connect(addLogo, &QPushButton::clicked, this, [this]() {
            QJsonArray patches = mBreak.value("logos").toArray();
            QJsonObject logo = GoPrBreakProfile::newLogo();
            logo.insert("front", QString());
            patches.append(logo);
            mBreak.insert("logos", patches);
            commitBreak();
            rebuildBreakLogos();
            mBreakLogo->setCurrentIndex(patches.size() - 1);
        });
        connect(resetLogo, &QPushButton::clicked, this, [this]() {
            const int index = mBreakLogo->currentIndex();
            QJsonArray patches = mBreak.value("logos").toArray();
            if (index < 0 || index >= patches.size())
                return;
            patches.replace(index, QJsonObject());
            while (!patches.isEmpty() && patches.last().toObject().isEmpty())
                patches.removeLast();
            if (patches.isEmpty()) mBreak.remove("logos"); else mBreak.insert("logos", patches);
            commitBreak();
            rebuildBreakLogos();
        });
    }

    void populateSlides()
    {
        mLoading = true;
        for (int i = 0; i < mDeck.slideCount(); ++i)
            mSlides->addItem(QString());
        refreshSlideNames();
        mLoading = false;
    }

    void refreshSlideNames()
    {
        for (int i = 0; i < mSlides->count(); ++i) {
            const int reveals = mDeck.slide(i).value("reveal").toArray().size();
            mSlides->item(i)->setText(reveals ? tr("Slide %1 · %2 reveals").arg(i + 1).arg(reveals)
                                               : tr("Slide %1").arg(i + 1));
        }
        mDelete->setEnabled(mDeck.slideCount() > 1);
    }

    QString textFromSlide(const QJsonObject &slide, bool markdown) const
    {
        QString text = slide.value(markdown ? "markdown" : "html").toString();
        const bool external = markdown ? (!text.contains('\n') && text.endsWith(".md", Qt::CaseInsensitive))
                                       : text.endsWith(".html", Qt::CaseInsensitive);
        return external ? mDraft.resourceContent(text, false) : text;
    }

    void loadSlide(int index, int selectedReveal = 0)
    {
        if (index < 0 || index >= mDeck.slideCount())
            return;
        mLoading = true;
        mCurrent = index;
        mSlides->setCurrentRow(index);
        const QJsonObject slide = mDeck.slide(index);
        mLoadedSlide = slide;
        mMarkdown = slide.contains("markdown");
        mLoadedText = textFromSlide(slide, mMarkdown);
        mDocument->setDefaultStyleSheet(slide.value("htmlstyle").toString(
            mDeck.settings().value("htmlstyle").toString()));
        mEditor->setAcceptRichText(!mMarkdown);
        if (mMarkdown) mEditor->setPlainText(mLoadedText); else mEditor->setHtml(mLoadedText);
        // QTextEdit normalises HTML when loading it.  The post-load form is
        // the comparison baseline, otherwise navigation would inline external
        // HTML files and mark untouched slides as changed.
        mLoadedText = baseText();
        mLoadedNotes = slide.value("notes").toString();
        mNotes->setPlainText(mLoadedNotes);
        mFragments = slide.value("reveal").toArray();
        mLoadedFragments = mFragments;
        mPreview->pictures = slide.value("images").toArray();
        mLoadedPictures = mPreview->pictures;
        mPreview->selector->clear();
        for (const auto &entry : mPreview->pictures)
            mPreview->selector->addItem(QFileInfo(entry.toObject().value("src").toString()).fileName());
        mBackground = slide.value("background").toString();
        mLoadedBackground = mBackground;
        updateBackgroundButton();
        rebuildParts(selectedReveal);
        updateContentReadOnly();
        mLoading = false;
        mEditor->setFocus();
        render();
        updateTitle();
    }

    QString baseText() const { return mMarkdown ? mEditor->toPlainText() : mEditor->toHtml(); }

    void storeFragment()
    {
        if (mLoading)
            return;
        const int row = mPart->currentIndex() - 1;
        if (row >= 0 && row < mFragments.size())
            mFragments.replace(row, mFragment->toPlainText());
    }

    void storeCurrent()
    {
        if (mLoading || mCurrent < 0)
            return;
        storeFragment();
        QJsonObject slide = mLoadedSlide;
        if (baseText() != mLoadedText)
            slide.insert(mMarkdown ? "markdown" : "html", baseText());
        if (mNotes->toPlainText() != mLoadedNotes)
            slide.insert("notes", mNotes->toPlainText());
        if (mFragments != mLoadedFragments)
            slide.insert("reveal", mFragments);
        if (mPreview->pictures != mLoadedPictures)
            slide.insert("images", mPreview->pictures);
        if (mBackground != mLoadedBackground) {
            if (mBackground.isEmpty()) slide.remove("background");
            else slide.insert("background", mBackground);
        }
        mDeck.setSlide(mCurrent, slide);
        for (auto it = mPreview->addedResources.cbegin(); it != mPreview->addedResources.cend(); ++it)
            mDeck.addResource(it.key(), it.value());
        mPreview->addedResources.clear();
        updateTitle();
    }

    void rebuildParts(int selected)
    {
        const QSignalBlocker blocker(mPart);
        mPart->clear();
        mPart->addItem(mMarkdown ? tr("Base · Markdown") : tr("Base · HTML"));
        for (int i = 0; i < mFragments.size(); ++i)
            mPart->addItem(tr("Reveal %1 · HTML").arg(i + 1));
        mPart->setCurrentIndex(qBound(0, selected, mPart->count() - 1));
        selectPart(mPart->currentIndex());
    }

    void selectPart(int row)
    {
        if (row < 0)
            return;
        mEditor->setVisible(row == 0);
        mTools->setVisible(row == 0 && !mMarkdown);
        mFragment->setVisible(row > 0);
        mRemoveStep->setEnabled(row > 0);
        if (row > 0) {
            const QSignalBlocker blocker(mFragment);
            mFragment->setPlainText(row - 1 < mFragments.size() ? mFragments.at(row - 1).toString()
                                                               : QString());
        }
        if (!mLoading)
            render();
    }

    QJsonObject renderRoot() const
    {
        QJsonObject root = mDeck.snapshot();
        root.insert("slides", QJsonArray{mDeck.slide(mCurrent)});
        QJsonArray resources = root.value("resources").toArray();
        for (auto it = mPreview->addedResources.cbegin(); it != mPreview->addedResources.cend(); ++it)
            resources.append(QJsonObject{{"name", it.key()}, {"content", it.value()}});
        root.insert("resources", resources);
        return root;
    }

    void render()
    {
        if (mCurrent < 0)
            return;
        mDraft.fromVariant(renderRoot().toVariantMap());
        GoPrStandardRenderer renderer;
        mPreview->image = renderer.render(mDraft, qMax(0, mPart->currentIndex()));
        mPreview->update();
    }

    void chooseBackgroundImage()
    {
        const QString fileName = QFileDialog::getOpenFileName(this, tr("Slide background image"), {},
                                                              tr("Images (*.png *.jpg *.jpeg)"));
        if (fileName.isEmpty())
            return;
        QFile file(fileName);
        const QByteArray bytes = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        if (QImage::fromData(bytes).isNull()) {
            QMessageBox::warning(this, tr("Slide background"), tr("Could not read this image."));
            return;
        }
        QString resourceName = QFileInfo(fileName).fileName();
        if (QFileInfo(resourceName).suffix().compare("jpeg", Qt::CaseInsensitive) == 0)
            resourceName = QFileInfo(resourceName).completeBaseName() + ".jpg";
        const QString name = QUuid::createUuid().toString(QUuid::WithoutBraces) + "/" + resourceName;
        mDeck.addResource(name, QString::fromLatin1(bytes.toBase64()));
        mBackground = name;
        updateContentReadOnly();
        updateBackgroundButton();
        storeCurrent();
        render();
    }

    void updateBackgroundButton()
    {
        QColor color(mBackground);
        QPixmap swatch(mBackgroundButton->iconSize());
        if (color.isValid()) {
            swatch.fill(color);
            mBackgroundButton->setIcon(QIcon(swatch));
            mBackgroundButton->setText(color.name());
        } else {
            mBackgroundButton->setIcon(QIcon());
            mBackgroundButton->setText(mBackground.isEmpty() ? tr("Deck default")
                                                              : QFileInfo(mBackground).fileName());
        }
    }

    void updateContentReadOnly()
    {
        const QString effective = mBackground.isEmpty()
            ? mDeck.settings().value("background").toString() : mBackground;
        const bool stream = !GoPrImageStream::source(effective).isEmpty();
        mEditor->setReadOnly(stream);
        mFragment->setReadOnly(stream);
        mNotes->setReadOnly(stream);
        mTools->setEnabled(!stream);
        mPart->setEnabled(!stream);
        mAddStep->setEnabled(!stream);
        mRemoveStep->setEnabled(!stream && mPart->currentIndex() > 0);
        mPreview->setEnabled(!stream);
        mAddPicture->setEnabled(!stream);
        mTabs->setTabText(0, stream ? tr("Slides (stream content is read-only)") : tr("Slides"));
    }

    void loadBreakOverride()
    {
        mBreak = mDeck.breakOverride();
        mLoading = true;
        mBreakBackgroundOverride->setChecked(mBreak.contains("background"));
        mBreakBackground->setEnabled(mBreakBackgroundOverride->isChecked());
        updateBreakBackground();
        rebuildBreakLogos();
        mLoading = false;
    }

    QColor inheritedBreakBackground() const
    {
        const QColor base(mBaseBreak.value("background").toString());
        return base.isValid() ? base : QColor(Qt::white);
    }
    QColor effectiveBreakBackground() const
    {
        const QColor value(mBreak.value("background").toString());
        return value.isValid() ? value : inheritedBreakBackground();
    }
    void updateBreakBackground()
    {
        const QColor value = effectiveBreakBackground();
        QPixmap swatch(mBreakBackground->iconSize());
        swatch.fill(value);
        mBreakBackground->setIcon(QIcon(swatch));
        mBreakBackground->setText(mBreak.contains("background") ? value.name()
            : tr("Inherited: %1").arg(mBaseBreak.contains("background") ? value.name() : tr("slide colour")));
    }

    void rebuildBreakLogos()
    {
        const bool wasLoading = mLoading;
        mLoading = true;
        const int selected = mBreakLogo->currentIndex();
        const int count = qMax(mBaseBreak.value("logos").toArray().size(),
                               mBreak.value("logos").toArray().size());
        const QSignalBlocker blocker(mBreakLogo);
        mBreakLogo->clear();
        for (int i = 0; i < count; ++i)
            mBreakLogo->addItem(tr("Logo %1").arg(i + 1));
        mBreakLogo->setCurrentIndex(qBound(0, selected, count - 1));
        showBreakLogo(mBreakLogo->currentIndex());
        mLoading = wasLoading;
    }

    void showBreakLogo(int index)
    {
        const bool wasLoading = mLoading;
        if (!mLoading && mBreakIndex >= 0)
            storeBreakLogo();
        mLoading = true;
        mBreakIndex = index;
        const QJsonArray patches = mBreak.value("logos").toArray();
        const QJsonArray bases = mBaseBreak.value("logos").toArray();
        const QJsonObject patch = index >= 0 && index < patches.size()
                                ? patches.at(index).toObject() : QJsonObject();
        const QJsonObject base = index >= 0 && index < bases.size()
                               ? bases.at(index).toObject() : QJsonObject();
        for (BreakField &field : mBreakFields) {
            const bool overridden = patch.contains(field.key);
            const QJsonValue effective = overridden ? patch.value(field.key) : base.value(field.key);
            field.overrideBox->setChecked(overridden);
            field.value->setEnabled(overridden);
            field.value->setText(field.key == "scale" ? QString::number(effective.toDouble())
                                                       : effective.toString());
            field.value->setPlaceholderText(base.contains(field.key)
                ? tr("Inherited: %1").arg(field.key == "scale" ? QString::number(base.value(field.key).toDouble())
                                                                  : base.value(field.key).toString())
                : tr("Not set in base profile"));
        }
        mLoading = wasLoading;
    }

    void storeBreakLogo()
    {
        if (mLoading)
            return;
        const int index = mBreakIndex;
        if (index < 0)
            return;
        QJsonArray patches = mBreak.value("logos").toArray();
        while (patches.size() <= index)
            patches.append(QJsonObject());
        QJsonObject patch = patches.at(index).toObject();
        for (const BreakField &field : mBreakFields) {
            if (!field.overrideBox->isChecked()) {
                patch.remove(field.key);
                continue;
            }
            if (field.key == "scale")
                patch.insert(field.key, field.value->text().toDouble());
            else
                patch.insert(field.key, field.value->text().trimmed());
        }
        patches.replace(index, patch);
        while (!patches.isEmpty() && patches.last().toObject().isEmpty())
            patches.removeLast();
        if (patches.isEmpty()) mBreak.remove("logos"); else mBreak.insert("logos", patches);
        commitBreak();
    }

    void commitBreak()
    {
        mDeck.setBreakOverride(mBreak);
        updateTitle();
    }

    void updateTitle()
    {
        QString title = tr("Edit presentation — %1").arg(QFileInfo(mPath).fileName());
        if (mDeck.isDirty())
            title += " *";
        setWindowTitle(title);
    }

    bool saveCurrent()
    {
        storeCurrent();
        storeBreakLogo();
        if (mPath.startsWith(":/")) {
            QMessageBox::information(this, tr("Save presentation"),
                                     tr("This built-in presentation is read-only. Use Save as instead."));
            return false;
        }
        QFile existing(mPath);
        const QByteArray currentDisk = existing.open(QIODevice::ReadOnly) ? existing.readAll() : QByteArray();
        if (currentDisk != mDiskData) {
            QMessageBox::warning(this, tr("Save presentation"),
                tr("The presentation changed on disk after the editor opened. "
                   "Reload it or use Save as to preserve both versions."));
            return false;
        }
        if (!mDeck.save(mPath)) {
            QMessageBox::warning(this, tr("Save presentation"), mDeck.errorString());
            return false;
        }
        mDiskData = mDeck.json();
        mLastSavedPath = mPath;
        mLastSavedData = mDiskData;
        updateTitle();
        return true;
    }

    void saveAs()
    {
        storeCurrent();
        storeBreakLogo();
        QFileDialog dialog(this, tr("Save presentation as"), QFileInfo(mPath).absolutePath(),
                           tr("Presentation (*.json)"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix("json");
        if (!dialog.exec())
            return;
        const QString target = dialog.selectedFiles().first();
        if (QFileInfo(target) == QFileInfo(mPath)) {
            QMessageBox::warning(this, tr("Save presentation"),
                                 tr("Use Save to overwrite the current presentation."));
            return;
        }
        if (!mDeck.save(target)) {
            QMessageBox::warning(this, tr("Save presentation"), mDeck.errorString());
            return;
        }
        if (!mCopies.contains(target))
            mCopies.append(target);
        mPath = target;
        mDiskData = mDeck.json();
        mLastSavedPath = target;
        mLastSavedData = mDiskData;
        mSave->setEnabled(true);
        updateTitle();
        QMessageBox::information(this, tr("Presentation saved"),
                                 tr("The edited copy was saved. The current presentation remains open."));
    }

    bool confirmClose()
    {
        if (!mDeck.isDirty())
            return true;
        QMessageBox prompt(QMessageBox::Warning, tr("Unsaved changes"),
                           tr("Save changes to the current presentation before closing?"),
                           QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        prompt.setDefaultButton(QMessageBox::Save);
        const int result = prompt.exec();
        if (result == QMessageBox::Cancel)
            return false;
        if (result == QMessageBox::Save)
            return saveCurrent();
        return true;
    }

    QString mPath;
    QByteArray mDiskData;
    QString mError;
    QStringList mCopies;
    QString mLastSavedPath;
    QByteArray mLastSavedData;
    GoPrEditorDeck mDeck;
    GoPrPresentation mDraft;
    QListWidget *mSlides = nullptr;
    QTabWidget *mTabs = nullptr;
    QPushButton *mAdd = nullptr;
    QPushButton *mDuplicate = nullptr;
    QPushButton *mDelete = nullptr;
    QTextEdit *mEditor = nullptr;
    GoPrTextDocument *mDocument = nullptr;
    FormattingBar *mTools = nullptr;
    QComboBox *mPart = nullptr;
    QPlainTextEdit *mFragment = nullptr;
    QPlainTextEdit *mNotes = nullptr;
    QPushButton *mAddStep = nullptr;
    QPushButton *mRemoveStep = nullptr;
    QPushButton *mAddPicture = nullptr;
    SlidePreview *mPreview = nullptr;
    QPushButton *mBackgroundButton = nullptr;
    QDialogButtonBox *mButtons = nullptr;
    QPushButton *mSave = nullptr;
    QPushButton *mSaveAs = nullptr;
    QTimer mDelay;
    int mCurrent = -1;
    bool mLoading = false;
    bool mMarkdown = false;
    QString mLoadedText;
    QString mLoadedNotes;
    QString mBackground;
    QString mLoadedBackground;
    QJsonArray mFragments;
    QJsonArray mLoadedFragments;
    QJsonArray mLoadedPictures;
    QJsonObject mLoadedSlide;
    QJsonObject mBaseBreak;
    QJsonObject mBreak;
    QCheckBox *mBreakBackgroundOverride = nullptr;
    QPushButton *mBreakBackground = nullptr;
    QComboBox *mBreakLogo = nullptr;
    QList<BreakField> mBreakFields;
    int mBreakIndex = -1;
};
}

//-------------------------------------------------------------------------------------------------
#if 0
void GoPrDeckTools::editSlide(GoPrPresentation &deck)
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
    connect(part, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog, selectPart);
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
#endif

void GoPrDeckTools::editSlide(GoPrPresentation &deck)
{
    const QString path = deck.url();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Edit presentation"), file.errorString());
        return;
    }
    const QByteArray data = file.readAll();
    GoPrEditorDeck source;
    if (!source.load(data)) {
        QMessageBox::warning(this, tr("Edit presentation"), source.errorString());
        return;
    }
    int revealStep = 0;
    const int playback = qMax(0, deck.currentSlide());
    const int initial = source.sourceSlideForPlayback(playback, &revealStep);
    if (initial < 0) {
        QMessageBox::warning(this, tr("Edit presentation"),
                             tr("The saved deck has changed. Reload it before editing."));
        return;
    }
    const QJsonArray baseLogos = mBreakFrame ? mBreakFrame->baseLogos() : QJsonArray();
    const QColor baseBackground = mBreakFrame ? mBreakFrame->baseBackground() : QColor();
    PresentationEditor editor(path, data, initial, revealStep, baseLogos, baseBackground, window());
    if (!editor.errorString().isEmpty()) {
        QMessageBox::warning(this, tr("Edit presentation"), editor.errorString());
        return;
    }
    editor.exec();
    if (editor.lastSavedPath() == path && !editor.lastSavedData().isEmpty())
        deck.fromJson(editor.lastSavedData());
    for (const QString &copy : editor.savedCopies()) {
        if (QMessageBox::question(this, tr("Presentation saved"),
            tr("Add %1 to Presentations? The projected deck will stay active.")
                .arg(QFileInfo(copy).fileName())) == QMessageBox::Yes)
            emit addCopy(copy);
    }
}
