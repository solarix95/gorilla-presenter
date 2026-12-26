#include "goprabstractrenderer.h"
#include "goprfilesource.h"
#include "goprbreakprofile.h"
#include "goprplayer.h"
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QTemporaryDir>

class RecordingRenderer : public GoPrAbstractRenderer
{
public:
    QImage render(const GoPrPresentation &presentation, int index) override
    {
        deck = &presentation;
        slide = index;
        return {};
    }

    const GoPrPresentation *deck = nullptr;
    int slide = -1;
};

// Keep checks active in release builds as well.
#define CHECK(condition) do { \
    if (!(condition)) { \
        qCritical() << "Failure on line" << __LINE__ << #condition; \
        return 1; \
    } \
} while (false)

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());
    QFile html(dir.filePath("example.html"));
    CHECK(html.open(QIODevice::WriteOnly));
    CHECK(html.write("local") == 5);
    html.close();

    QFile json(dir.filePath("first.json"));
    CHECK(json.open(QIODevice::WriteOnly));
    CHECK(json.write(R"({"settings":{},"slides":[{"html":"example.html"},{}]})") > 0);
    json.close();
    GoPrPresentation first(new GoPrFileSource(json.fileName()));
    first.init();
    CHECK(first.slideCount() == 2);
    CHECK(first.resourceContent("example.html", false) == "local");
    CHECK(first.resourceContent("missing.html", false).isEmpty());

    QImage topic(16, 16, QImage::Format_RGB32);
    topic.fill(Qt::blue);
    CHECK(topic.save(dir.filePath("topic.png")));
    auto company = GoPrBreakProfile::newLogo();
    company.insert("front", "company.png");
    company.insert("back", "default.png");
    const QJsonArray base{company, company};
    GoPrBreakProfile::Overlay profile{base, Qt::black};
    GoPrPresentation training;
    CHECK(training.fromJson(R"({"settings":{"break-screen":{"logos":[{"back":"topic.png"}]}},
                                  "slides":[{}]})"));
    profile.apply(QJsonObject::fromVariantMap(training.attribute("break-screen", QVariant()).toMap()),
                  json.fileName());
    CHECK(!profile.invalid && profile.background == Qt::black);
    auto expected = company;
    expected.insert("back", dir.filePath("topic.png"));
    CHECK(profile.logos.at(0).toObject() == expected);
    CHECK(profile.logos.at(1).toObject() == company && base.at(0).toObject() == company);
    GoPrBreakProfile::Overlay fallback{base, Qt::black};
    fallback.apply({{"background", "#123456"}, {"logos", QJsonArray{
        QJsonObject{{"back", "missing.png"}, {"scale", 0}}, QJsonObject{{"spin", "1,0,0"}}}}},
        json.fileName());
    CHECK(fallback.invalid && fallback.background == QColor("#123456"));
    CHECK(fallback.logos.at(0).toObject() == company);
    CHECK(fallback.logos.at(1).toObject().value("spin").toString() == "1,0,0");

    GoPrPresentation reveal;
    CHECK(!reveal.fromJson(R"({"settings":{},"slides":[{"reveal":"text"}]})"));
    CHECK(!reveal.fromJson(R"({"settings":{},"slides":[{"reveal":[1]}]})"));
    CHECK(reveal.fromJson(R"({"settings":{"advance-ms":500},"slides":[
        {"markdown":"# Title","notes":"Hint","reveal":["First","Second"],
         "images":[{"src":"image.png","x":0.75,"y":0.5,"width":0.25}]},{"advance-ms":0}]})"));
    CHECK(reveal.slideCount() == 4);
    for (int step = 0; step < 3; ++step) {
        CHECK(reveal.slideString(step, "_visibleFragments").toInt() == step);
        CHECK(reveal.slideString(step, "notes") == "Hint");
        CHECK(reveal.slideString(step, "markdown") == "# Title");
        const auto images = reveal.slideString(step, "images").toList();
        CHECK(images.size() == 1);
        CHECK(images.first().toMap().value("x").toDouble() == 0.75);
        CHECK(reveal.slideString(step, "advance-ms").toInt() == 500);
    }
    CHECK(reveal.slideString(3, "images").toList().isEmpty());
    CHECK(reveal.slideString(3, "advance-ms").toInt() == 0);

    GoPrPresentation second;
    CHECK(!second.fromJson("{"));
    CHECK(!second.lastError().isEmpty());
    CHECK(!second.fromJson(R"({"settings":{},"slides":[]})"));
    CHECK(!second.fromJson(R"({"settings":{},"slides":[1]})"));
    CHECK(second.fromJson(R"({"settings":{},"slides":[{}],
        "resources":[{"name":"example.html","content":"embedded"}]})"));
    CHECK(second.lastError().isEmpty());
    CHECK(second.resourceContent("example.html", false) == "embedded");

    RecordingRenderer renderer;
    GoPrPlayer player;
    player.setRenderer(&renderer);
    player.addPresentation(&first);
    player.addPresentation(&second);
    CHECK(renderer.deck == &first && renderer.slide == 0);
    player.prevSlide();
    CHECK(first.currentSlide() == 0);
    player.nextSlide();
    CHECK(renderer.slide == 1);
    player.nextPresentation();
    CHECK(renderer.deck == &second && renderer.slide == 0);
    player.prevPresentation();
    CHECK(renderer.deck == &first && renderer.slide == 1);
    CHECK(!first.fromJson("{"));
    CHECK(first.currentSlide() == 1 && first.slideCount() == 2);
    CHECK(first.fromJson(R"({"settings":{},"slides":[{"markdown":"# Updated"}]})"));
    CHECK(first.currentSlide() == 0 && renderer.slide == 0);
    CHECK(first.slideString(0, "markdown") == "# Updated");
    CHECK(!player.setCurrent(player.count()));
    CHECK(player.current() == 0);
    return 0;
}
