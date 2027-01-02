#include <QDebug>
#include <QFont>
#include <QFontMetrics>
#include <QTextDocument>
#include <QTextCursor>
#include "goprtextdocument.h"
#include "goprstandardrenderer.h"
#include "streams/goprimagestream.h"
#include "goprpresentation.h"

//-------------------------------------------------------------------------------------------------
GoPrStandardRenderer::GoPrStandardRenderer()
{
}

//-------------------------------------------------------------------------------------------------
QImage GoPrStandardRenderer::render(const GoPrPresentation &presentation, int slideIndex)
{
    QImage slide = createBackground(presentation, slideIndex);

    QPainter p(&slide);
    renderSlide(p, slide.rect().size(), presentation, slideIndex);

    const QString header = presentation.slideString(slideIndex, "header", QString()).toString();
    const QString footer = presentation.slideString(slideIndex, "footer", QString()).toString();
    if (!header.isEmpty() || !footer.isEmpty()) {
        QFont font = p.font();
        font.setPointSizeF(qMax(10.0, slide.height() / 45.0));
        p.setFont(font);
        p.setPen(QColor(0, 0, 0, 180));
        const int marginX = qMax(8, slide.width() / 80);
        const int marginY = qMax(8, slide.height() / 80);
        const int lineHeight = QFontMetrics(font).height();
        const QRect headerRect(marginX, marginY, slide.width() - 2 * marginX, lineHeight);
        const QRect footerRect(marginX, slide.height() - marginY - lineHeight,
                               slide.width() - 2 * marginX, lineHeight);
        p.drawText(headerRect, Qt::AlignLeft | Qt::AlignTop, header);
        p.drawText(footerRect, Qt::AlignLeft | Qt::AlignBottom, footer);
    }

    // Slide numbering is opt-in so existing presentations keep their exact
    // appearance.  The number follows the playback position, including reveal
    // steps, which is the position shown by the controller.
    const QString numbering = presentation.slideString(slideIndex, "slide-numbering", "false").toString();
    if (numbering.compare("true", Qt::CaseInsensitive) == 0 || numbering == "1") {
        const QString format = presentation.slideString(slideIndex, "slide-number-format", "%1 / %2").toString();
        const QString label = format.arg(slideIndex + 1).arg(presentation.slideCount());
        QFont font = p.font();
        font.setPointSizeF(qMax(10.0, slide.height() / 45.0));
        p.setFont(font);
        p.setPen(QColor(0, 0, 0, 180));
        const QRect margin = slide.rect().adjusted(0, 0, -qMax(8, slide.width() / 80),
                                                    -qMax(8, slide.height() / 80));
        p.drawText(margin, Qt::AlignRight | Qt::AlignBottom, label);
    }

    compositeBackground(slide,presentation, slideIndex);
    return slide;
}

//-------------------------------------------------------------------------------------------------
QImage GoPrStandardRenderer::createBackground(const GoPrPresentation &p, int slideIndex)
{
    QImage slide(p.attribute("size", QSize(800,600)),QImage::Format_ARGB32);

    QString background = p.slideString(slideIndex,"background",QString()).toString();
    // A stream reaches the static renderer only when playback is unavailable.
    if (!GoPrImageStream::source(background).isEmpty()) {
        slide.fill(p.slideColor(slideIndex, "clearcolor", Qt::white));
    } else if (background.toLower().endsWith(".jpg") || background.toLower().endsWith(".png")) {
        QImage backgroundImage = QImage::fromData(QByteArray::fromBase64(p.resourceContent(background, true).toLatin1()));
        // Preserve the text layer even if a background file is missing.
        if (backgroundImage.isNull())
            slide.fill(p.slideColor(slideIndex, "clearcolor", Qt::white));
        else
            slide = backgroundImage.scaled(slide.size());
    } else {
        slide.fill(backgroundColor("background",p,slideIndex));
    }
    return slide;
}

//-------------------------------------------------------------------------------------------------
QColor GoPrStandardRenderer::backgroundColor(const QString &key, const GoPrPresentation &p, int slideIndex) const
{
    QString background = p.slideString(slideIndex,key,QString()).toString();
    return background.isEmpty() ? QColor(Qt::transparent) : QColor(background);
}

//-------------------------------------------------------------------------------------------------
void GoPrStandardRenderer::renderSlide(QPainter &p, const QSize &size, const GoPrPresentation &presentation, int slideIndex)
{
    renderByTextDocument(p,size,presentation,slideIndex);

    // Normalised centres keep placement independent of the canvas resolution.
    const auto pictures = presentation.slideString(slideIndex, "images").toList();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    for (const auto &entry : pictures) {
        const auto picture = entry.toMap();
        const double width = picture.value("width").toDouble() * size.width();
        if (width <= 0 || width > size.width())
            continue;
        const auto name = picture.value("src").toString();
        const auto data = presentation.resourceContent(name, true);
        const auto image = QImage::fromData(QByteArray::fromBase64(data.toLatin1()));
        if (image.isNull())
            continue;
        QRectF target(0, 0, width, width * image.height() / image.width());
        target.moveCenter(QPointF(picture.value("x").toDouble() * size.width(),
                                  picture.value("y").toDouble() * size.height()));
        p.drawImage(target, image);
    }
}

//-------------------------------------------------------------------------------------------------
void GoPrStandardRenderer::compositeBackground(QImage &image, const GoPrPresentation &presentation,int slideIndex)
{
    if (!image.hasAlphaChannel())
        return;

    QColor bg = backgroundColor("clearcolor",presentation, slideIndex);

    for (int y=0; y<image.height(); y++)
        for (int x = 0; x < image.width(); x++) {
            QRgb c = image.pixel(x,y);
            int alpha = qAlpha(c);
            if (alpha == 255)
                continue;
            float mix = alpha/255.0f;
            QColor p = QColor(qRed(c)*mix + bg.red()*(1.0-mix),qGreen(c)*mix + bg.green()*(1-mix),qBlue(c)*mix + bg.blue()*(1-mix),alpha);
            image.setPixel(x,y,p.rgba());
        }
}

//-------------------------------------------------------------------------------------------------
void GoPrStandardRenderer::renderByTextDocument(QPainter &p, const QSize &size, const GoPrPresentation &presentation, int slideIndex)
{
    // A missing or invalid scale must not cause division by zero in page layout.
    const int scaleUp = qMax(1, presentation.slideString(slideIndex, "html-scale", "1").toInt());

    // QTextDocument doc;
    GoPrTextDocument doc(presentation);
    doc.setPageSize(QSize(size.width()/scaleUp, size.height()/scaleUp));

    doc.setDefaultStyleSheet(presentation.slideString(slideIndex,"htmlstyle",QString("")).toString());

    const int visible = presentation.slideString(slideIndex, "_visibleFragments").toInt();
    const auto fragments = presentation.slideString(slideIndex, "reveal").toList();
    QString extra;
    for (int i = 0; i < visible; ++i)
        extra += fragments.at(i).toString();

    QString markdown = presentation.slideString(slideIndex, "markdown").toString();
    if (!markdown.isEmpty()) {
        if (!markdown.contains('\n') && markdown.endsWith(".md", Qt::CaseInsensitive))
            markdown = presentation.resourceContent(markdown, false);
        doc.setMarkdown(markdown);
        if (!extra.isEmpty()) {
            QTextCursor cursor(&doc);
            cursor.movePosition(QTextCursor::End);
            cursor.insertBlock();
            cursor.insertHtml(extra);
        }
    } else {
        QString html = presentation.slideString(slideIndex, "html").toString();
        if (html.endsWith(".html", Qt::CaseInsensitive))
            html = presentation.resourceContent(html, false);
        doc.setHtml(html + extra);
    }

    float startX = (size.width()  - doc.size().width()*scaleUp)  / 2;
    float startY = (size.height() - doc.size().height()*scaleUp) / 2;

    p.save();
    p.translate(startX,startY);
    p.scale(scaleUp,scaleUp);
    p.setRenderHints(QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform	| QPainter::Antialiasing, true);
    doc.drawContents(&p,QRectF(0,0,size.width()*scaleUp,size.height()*scaleUp));
    p.restore();
}

//-------------------------------------------------------------------------------------------------
void GoPrStandardRenderer::renderByWebView(QPainter &p, const QSize &size, const GoPrPresentation &presentation, int slideIndex)
{

}
